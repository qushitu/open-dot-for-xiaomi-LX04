/* Independent LX04 Linux voice terminal. The local relay owns API credentials. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <math.h>
#include <netinet/tcp.h>
#include <openssl/ssl.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <tinyalsa/asoundlib.h>
#include <zlib.h>
#include "standby-dashboard.h"

#define WIDTH 800
#define HEIGHT 480
#define CARD_W 400
#define CARD_H 240
#ifndef RELAY
#error "Define RELAY as your own relay IPv4 address"
#endif
#ifndef PORT
#define PORT 18746
#endif
enum ui_state { OFFLINE, READY, LISTENING, SPEAKING, SLEEPING, CONNECTING, THINKING, UI_STATE_COUNT };
static atomic_int active, state = CONNECTING, mic_fd = -1, speaker_fd = -1, tapped, button_pressed, mic_peak, speaker_peak;
static SSL_CTX *tls;
static char token[96];
static pthread_mutex_t card_lock=PTHREAD_MUTEX_INITIALIZER;
static unsigned char card_pixels[CARD_W*CARD_H];
static double card_expires;
static pthread_mutex_t dashboard_lock=PTHREAD_MUTEX_INITIALIZER;
static uint32_t dashboard_epoch;
static double dashboard_received;
static int dashboard_temperature=DASH_TEMP_UNKNOWN;
static unsigned dashboard_icon;
static struct dashboard_frame dashboard_image;

static int is_standby(int mode) {
    return mode==READY || mode==SLEEPING;
}


struct link { int fd; SSL *ssl; };
struct display {
    int fd;
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    unsigned char *memory;
    unsigned draw_yoffset;
    int page_flip;
    unsigned char *labels[UI_STATE_COUNT];
};

static double monotonic_time(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static void receive_dashboard(const unsigned char *data,uint32_t length) {
    if (length!=7 || data[6]>3) return;
    uint32_t epoch;
    uint16_t temperature;
    memcpy(&epoch,data,4);
    memcpy(&temperature,data+4,2);
    epoch=ntohl(epoch);
    int value=(int16_t)ntohs(temperature);
    if (epoch<1700000000u || (value!=DASH_TEMP_UNKNOWN && (value<-80 || value>65))) return;
    pthread_mutex_lock(&dashboard_lock);
    dashboard_epoch=epoch;
    dashboard_received=monotonic_time();
    dashboard_temperature=value;
    dashboard_icon=data[6];
    pthread_mutex_unlock(&dashboard_lock);
}

static void clear_card(void) {
    pthread_mutex_lock(&card_lock);
    card_expires=0;
    pthread_mutex_unlock(&card_lock);
}

static void receive_card(const unsigned char *data,uint32_t length) {
    if (!length) { clear_card(); return; }
    if (length<3) return;
    unsigned seconds=(unsigned)data[0]*256+data[1];
    if (seconds<1 || seconds>60) return;
    unsigned char pixels[CARD_W*CARD_H];
    uLongf size=sizeof(pixels);
    if (uncompress(pixels,&size,data+2,length-2)!=Z_OK || size!=sizeof(pixels)) return;
    pthread_mutex_lock(&card_lock);
    memcpy(card_pixels,pixels,sizeof(pixels));
    card_expires=monotonic_time()+seconds;
    pthread_mutex_unlock(&card_lock);
}

static int read_all(SSL *ssl, void *buf, size_t size) {
    size_t offset = 0;
    while (offset < size && atomic_load(&active)) {
        int n = SSL_read(ssl, (char *)buf + offset, size - offset);
        if (n <= 0) return -1;
        offset += n;
    }
    return offset == size ? 0 : -1;
}
static int write_all(SSL *ssl, const void *buf, size_t size) {
    size_t offset = 0;
    while (offset < size && atomic_load(&active)) {
        int n = SSL_write(ssl, (const char *)buf + offset, size - offset);
        if (n <= 0) return -1;
        offset += n;
    }
    return offset == size ? 0 : -1;
}
static int send_frame(SSL *ssl, unsigned char type, const void *data, uint32_t length) {
    unsigned char header[5];
    uint32_t be = htonl(length);
    header[0] = type;
    memcpy(header + 1, &be, 4);
    return write_all(ssl, header, 5) || (length && write_all(ssl, data, length));
}
static void close_link(struct link *link) {
    if (link->ssl) SSL_free(link->ssl);
    if (link->fd >= 0) close(link->fd);
}
static struct link connect_role(const char *role, atomic_int *fd_slot) {
    struct link link = {.fd = -1, .ssl = NULL};
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(PORT)};
    inet_pton(AF_INET, RELAY, &addr.sin_addr);
    link.fd = socket(AF_INET, SOCK_STREAM, 0);
    if (link.fd < 0) return link;
    atomic_store(fd_slot, link.fd);
    struct timeval timeout = {.tv_sec = 12};
    setsockopt(link.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(link.fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    int one = 1;
    setsockopt(link.fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    int flags = fcntl(link.fd, F_GETFL, 0);
    fcntl(link.fd, F_SETFL, flags | O_NONBLOCK);
    int rc = connect(link.fd, (struct sockaddr *)&addr, sizeof(addr));
    if (rc < 0 && errno == EINPROGRESS) {
        struct pollfd p = {.fd=link.fd,.events=POLLOUT};
        int error = 0; socklen_t length=sizeof(error);
        rc = poll(&p, 1, 5000);
        if (rc <= 0 || getsockopt(link.fd,SOL_SOCKET,SO_ERROR,&error,&length) || error) goto failed;
    } else if (rc < 0) goto failed;
    fcntl(link.fd, F_SETFL, flags);
    link.ssl = SSL_new(tls);
    if (!link.ssl) goto failed;
    SSL_set_fd(link.ssl, link.fd);
    if (!X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(link.ssl), RELAY)) goto failed;
    if (SSL_connect(link.ssl) != 1) goto failed;
    char hello[128];
    int size = snprintf(hello, sizeof(hello), "%s %s\n",role,token);
    if (size < 0 || size >= (int)sizeof(hello) || write_all(link.ssl,hello,size)) goto failed;
    char reply[3];
    if (read_all(link.ssl,reply,3) || memcmp(reply,"OK\n",3)) goto failed;
    return link;
failed:
    close_link(&link);
    atomic_store(fd_slot, -1);
    link.fd = -1;
    link.ssl = NULL;
    return link;
}
static unsigned peak(const int16_t *samples, unsigned count) {
    unsigned result = 0;
    for (unsigned i=0;i<count;i++) {
        unsigned a = samples[i] < 0 ? -(int)samples[i] : samples[i];
        if (a>result) result=a;
    }
    return result;
}
static struct pcm *open_pcm(unsigned device, unsigned flags, unsigned channels) {
    struct pcm_config cfg = {
        .channels=channels,.rate=48000,.period_size=1024,.period_count=4,
        .format=PCM_FORMAT_S16_LE,.start_threshold=0,.stop_threshold=0,.silence_threshold=0
    };
    struct pcm *pcm=pcm_open(0,device,flags,&cfg);
    if (!pcm || !pcm_is_ready(pcm)) {
        if (pcm) pcm_close(pcm);
        return NULL;
    }
    return pcm;
}
static void *mic_loop(void *unused) {
    (void)unused;
    struct link link=connect_role("MIC",&mic_fd);
    struct pcm *pcm=NULL;
    if (link.ssl) pcm=open_pcm(1,PCM_IN,1);
    if (pcm) {
        int16_t samples[1024];
        while (atomic_load(&active)) {
            if (atomic_exchange(&tapped,0) && send_frame(link.ssl,'T',NULL,0)) break;
            if (atomic_exchange(&button_pressed,0) && send_frame(link.ssl,'B',NULL,0)) break;
            int frames=pcm_readi(pcm,samples,1024);
            if (frames<=0) { fprintf(stderr,"capture: %s\n",pcm_get_error(pcm)); break; }
            atomic_store(&mic_peak,peak(samples,frames));
            if (send_frame(link.ssl,'A',samples,frames*sizeof(*samples))) break;
        }
        pcm_close(pcm);
    }
    close_link(&link);
    atomic_store(&mic_fd,-1);
    atomic_store(&active,0);
    return NULL;
}
static void *speaker_loop(void *unused) {
    (void)unused;
    struct link link=connect_role("SPK",&speaker_fd);
    struct pcm *pcm=NULL;
    int16_t previous=0;
    if (link.ssl) while (atomic_load(&active)) {
        unsigned char hdr[5];
        if (read_all(link.ssl,hdr,5)) break;
        uint32_t length;
        memcpy(&length,hdr+1,4); length=ntohl(length);
        if (length>16384) break;
        unsigned char data[16384];
        if (read_all(link.ssl,data,length)) break;
        if (hdr[0]=='S' && length==1 && data[0]<UI_STATE_COUNT) {
            atomic_store(&state,data[0]);
            if (data[0]==SLEEPING) clear_card();
            if (data[0]!=SPEAKING && pcm) { pcm_close(pcm); pcm=NULL; previous=0; }
        } else if (hdr[0]=='D') {
            receive_dashboard(data,length);
        } else if (hdr[0]=='C') {
            receive_card(data,length);
        } else if (hdr[0]=='P' && length && !(length&1)) {
            if (!pcm) pcm=open_pcm(0,PCM_OUT,2);
            if (!pcm) break;
            unsigned n=length/2;
            int16_t stereo[32768];
            const int16_t *input=(const int16_t *)data;
            for (unsigned i=0;i<n;i++) {
                int value=input[i];
                int16_t a=(int16_t)(((int)previous+value)*0.325f);
                int16_t b=(int16_t)(value*0.65f);
                stereo[4*i]=stereo[4*i+1]=a;
                stereo[4*i+2]=stereo[4*i+3]=b;
                previous=value;
            }
            atomic_store(&speaker_peak,peak(stereo,4*n));
            unsigned offset=0;
            while (offset<2*n) {
                int written=pcm_writei(pcm,stereo+2*offset,2*n-offset);
                if (written<0) { fprintf(stderr,"playback: %s\n",pcm_get_error(pcm)); break; }
                /* TinyALSA 1.1.1 returns zero after its initial successful write. */
                offset+=written?(unsigned)written:2*n-offset;
            }
            if (offset!=2*n) break;
        }
    }
    if (pcm) pcm_close(pcm);
    close_link(&link);
    atomic_store(&speaker_fd,-1);
    atomic_store(&active,0);
    return NULL;
}

static uint32_t rgb(const struct fb_var_screeninfo *v,unsigned r,unsigned g,unsigned b) {
    return (((r*((1u<<v->red.length)-1))/255u)<<v->red.offset) |
           (((g*((1u<<v->green.length)-1))/255u)<<v->green.offset) |
           (((b*((1u<<v->blue.length)-1))/255u)<<v->blue.offset) |
           (v->transp.length?(((1u<<v->transp.length)-1)<<v->transp.offset):0);
}
static void brightness(int level) {
    FILE *f=fopen("/sys/class/leds/lcd-backlight/brightness","w");
    if (f) { fprintf(f,"%d\n",level); fclose(f); }
}
static int display_init(struct display *d) {
    memset(d,0,sizeof(*d));
    d->fd=open("/dev/fb0",O_RDWR);
    if (d->fd<0 || ioctl(d->fd,FBIOGET_VSCREENINFO,&d->v) ||
        ioctl(d->fd,FBIOGET_FSCREENINFO,&d->f)) return -1;
    if (d->v.xres!=480 || d->v.yres!=800 || d->v.bits_per_pixel!=32) return -1;
    d->memory=mmap(NULL,d->f.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,d->fd,0);
    if (d->memory==MAP_FAILED) return -1;
    d->page_flip=d->v.yres_virtual>=2*d->v.yres &&
        d->f.smem_len>=(size_t)2*d->v.yres*d->f.line_length &&
        d->v.xoffset==0 && (d->v.yoffset==0 || d->v.yoffset==d->v.yres);
    for (int i=0;i<UI_STATE_COUNT;i++) {
        char path[64]; snprintf(path,sizeof(path),"/usr/share/lx04/ui-%d.raw",i);
        FILE *f=fopen(path,"rb");
        if (!f) continue;
        d->labels[i]=malloc(WIDTH*HEIGHT);
        if (!d->labels[i] || fread(d->labels[i],1,WIDTH*HEIGHT,f)!=WIDTH*HEIGHT) {
            free(d->labels[i]); d->labels[i]=NULL;
        }
        fclose(f);
    }
    ioctl(d->fd,FBIOBLANK,FB_BLANK_UNBLANK);
    return 0;
}
/* Render the entire next image to an off-screen framebuffer page before displaying it.
   If this framebuffer cannot pan, copy the completed frame to the current visible page. */
static void begin_frame(struct display *d) {
    d->draw_yoffset=d->page_flip?(d->v.yoffset?0:d->v.yres):d->v.yoffset;
}

static void present_frame(struct display *d) {
    if (d->page_flip) {
        struct fb_var_screeninfo next=d->v;
        next.yoffset=d->draw_yoffset;
        next.activate=FB_ACTIVATE_VBL;
        if (ioctl(d->fd,FBIOPAN_DISPLAY,&next)==0) {
            d->v.yoffset=d->draw_yoffset;
            return;
        }
        /* Some device revisions reject the VBL activation flag, but allow normal pan. */
        next.activate=FB_ACTIVATE_NOW;
        if (ioctl(d->fd,FBIOPAN_DISPLAY,&next)==0) {
            d->v.yoffset=d->draw_yoffset;
            return;
        }
        size_t bytes=(size_t)d->v.yres*d->f.line_length;
        memmove(d->memory+(size_t)d->v.yoffset*d->f.line_length,
                d->memory+(size_t)d->draw_yoffset*d->f.line_length,bytes);
        d->page_flip=0;
    }
    d->v.activate=FB_ACTIVATE_NOW;
    ioctl(d->fd,FBIOPAN_DISPLAY,&d->v);
}

static void refresh_dashboard(double now,int dial) {
    static double rendered=-10;
    static int previous_dial=-1;
    if (previous_dial==dial && now-rendered<1) return;
    rendered=now;
    previous_dial=dial;
    pthread_mutex_lock(&dashboard_lock);
    time_t local=(time_t)dashboard_epoch;
    if (dashboard_epoch) local+=(time_t)(now-dashboard_received);
    int temp=dashboard_temperature;
    unsigned icon=dashboard_icon;
    if (now-dashboard_received>7200) {temp=DASH_TEMP_UNKNOWN;icon=0;}
    pthread_mutex_unlock(&dashboard_lock);
    render_dashboard(&dashboard_image,local,temp,icon,dial);
}

static void draw_dashboard(struct display *d,double now) {
    refresh_dashboard(now,1);
    begin_frame(d);
    for (int y=0;y<HEIGHT;y++) for (int x=0;x<WIDTH;x++) {
        const unsigned char *c=dashboard_image.pixels[y][x];
        unsigned nx=y,ny=WIDTH-1-x;
        uint32_t *pixel=(uint32_t *)(d->memory+(ny+d->draw_yoffset)*d->f.line_length+(nx+d->v.xoffset)*4);
        *pixel=rgb(&d->v,c[0],c[1],c[2]);
    }
    present_frame(d);
}

/* Soft-edged dark eyes, independently shaped for each native UI state. */
/* Card pixels stay separate from the animated face and expire on device time. */
static int draw_card(struct display *d,double now) {
    pthread_mutex_lock(&card_lock);
    if (card_expires<=now) {
        pthread_mutex_unlock(&card_lock);
        return 0;
    }
    refresh_dashboard(now,0);
    begin_frame(d);
    for (int y=0;y<HEIGHT;y++) for (int x=0;x<WIDTH;x++) {
        const unsigned char *base=dashboard_image.pixels[y][x];
        unsigned r=base[0],g=base[1],b=base[2];
        int dx=x-254,dy=y-240;
        if (dx*dx+dy*dy<194*194 && x>=84 && x<424 && y>=138 && y<342) {
            int ix=(x-84)*CARD_W/340,iy=(y-138)*CARD_H/204;
            r=g=b=card_pixels[iy*CARD_W+ix];
        }
        unsigned nx=y,ny=WIDTH-1-x;
        uint32_t *pixel=(uint32_t *)(d->memory+(ny+d->draw_yoffset)*d->f.line_length+(nx+d->v.xoffset)*4);
        *pixel=rgb(&d->v,r,g,b);
    }
    present_frame(d);
    pthread_mutex_unlock(&card_lock);
    return 1;
}

static float eye_distance(float x,float y,float w,float h) {
    float corner=fminf(w,h)*0.5f;
    float dx=fabsf(x)-w*.5f+corner;
    float dy=fabsf(y)-h*.5f+corner;
    float outside=hypotf(fmaxf(dx,0),fmaxf(dy,0));
    float distance=outside+fminf(fmaxf(dx,dy),0)-corner;
    return distance;
}

struct face_pose {
    float x,y,radius,yaw,pitch,roll,eye_width,eye_height,blink;
};

static struct face_pose animate_face(int mode,double now,float level) {
    static double origin=-1,previous_time,mode_since,next_blink,blink_start=-1;
    static int previous_mode=-1;
    static struct face_pose pose,return_start;
    static float yaw_velocity,return_velocity,return_target;
    static double return_begin=-1,return_duration;
    if (origin<0) origin=now;
    float t=(float)(now-origin);
    int new_pose=previous_mode<0 || now-previous_time>1;
    if (mode!=previous_mode || new_pose) mode_since=now;
    if (new_pose || mode==CONNECTING) return_begin=-1;
    if (!new_pose && previous_mode==CONNECTING && mode!=CONNECTING) {
        /* Preserve the current angle and angular velocity when the network is ready. */
        return_start=pose;
        return_velocity=yaw_velocity;
        float shortest=atan2f(sinf(-pose.yaw),cosf(-pose.yaw));
        return_target=pose.yaw+shortest;
        return_begin=now;
        return_duration=.85+.56*fabsf(shortest);
    }
    float age=(float)(now-mode_since);
    struct face_pose target={254,240,194,0,0,0,51,105,0};
    switch (mode) {
    case LISTENING: {
        /* A short acknowledgement nod, followed by quiet pauses between nods. */
        float phase=fmodf(age+.35f,3.9f);
        float nod=0;
        if (phase>.65f && phase<1.55f) {
            float wave=sinf((phase-.65f)/.90f*(float)M_PI);
            nod=wave*wave;
        }
        target.x+=5*sinf(t*.54f);
        target.y+=3*sinf(t*.77f)+11*nod;
        target.yaw=.055f*sinf(t*.49f);
        target.pitch=.035f*sinf(t*.72f)-.18f*nod;
        target.roll=.035f*sinf(t*.42f);
        target.radius+=1.2f*nod;
        target.eye_height+=7*level-4*nod;
        break;
    }
    case THINKING: {
        /* Slow exploratory turns, upward glances, and coordinated head tilts. */
        float turn=sinf(age*.88f+1.0f);
        float glance=sinf(age*1.24f+.42f);
        target.x-=20*turn+7*sinf(age*.47f);
        target.y-=6+10*glance;
        target.yaw=-.40f*turn-.07f*sinf(age*1.66f);
        target.pitch=-.13f+.15f*glance;
        target.roll=.28f*turn+.08f*sinf(age*1.36f);
        target.radius+=1.9f*sinf(age*.82f);
        target.eye_width=48;
        target.eye_height=93+7*glance;
        break;
    }
    case SPEAKING: {
        /* Speech energy adds restrained emphasis to a continuous expressive gesture. */
        float turn=sinf(age*1.32f+.30f);
        float nod=sinf(age*2.08f);
        target.x+=23*turn+6*sinf(age*.63f);
        target.y+=10*nod+4*sinf(age*.87f)-6*level;
        target.yaw=.34f*turn+.11f*sinf(age*.71f);
        target.pitch=.16f*nod-.10f*level;
        target.roll=.20f*sinf(age*1.23f+.5f);
        target.radius+=3.5f*level+1.8f*sinf(age*.84f);
        target.eye_width=49+6*level;
        target.eye_height=91+18*level+3*nod;
        break;
    }
    case CONNECTING:
        /* Slowly accelerate into a steady, unhurried horizontal revolution. */
        target.x+=3*sinf(age*.85f);
        target.y+=2*sinf(age*1.05f);
        target.eye_height=92;
        break;
    case OFFLINE:
        target.y+=9;
        target.yaw=-.12f;
        target.pitch=.13f;
        target.roll=.13f;
        target.eye_height=48;
        break;
    default:
        break;
    }

    float dt=(float)fmin(.25,fmax(0,now-previous_time));
    float blend=1-expf(-dt*(mode==LISTENING?10.5f:6.5f));
    if (new_pose) {
        pose=target;
        yaw_velocity=0;
        next_blink=now+2.4;
    } else if (return_begin>=0) {
        /* Cubic Hermite yaw preserves the spin velocity at the beginning and arrives
           at zero velocity. Other pose components ease to a neutral attentive face. */
        float u=fminf(1,(float)((now-return_begin)/return_duration));
        float u2=u*u,u3=u2*u;
        float ease=3*u2-2*u3;
        float from_tangent=u3-2*u2+u;
        pose.yaw=return_start.yaw+(return_target-return_start.yaw)*ease+
            return_velocity*(float)return_duration*from_tangent;
        yaw_velocity=((return_target-return_start.yaw)*(6*u-6*u2)/
            (float)return_duration)+return_velocity*(3*u2-4*u+1);
        pose.x=return_start.x+(254-return_start.x)*ease;
        pose.y=return_start.y+(240-return_start.y)*ease;
        pose.radius=return_start.radius+(194-return_start.radius)*ease;
        pose.pitch=return_start.pitch*(1-ease);
        pose.roll=return_start.roll*(1-ease);
        pose.eye_width=return_start.eye_width+(51-return_start.eye_width)*ease;
        pose.eye_height=return_start.eye_height+(105-return_start.eye_height)*ease;
        if (u>=1) {
            pose.yaw=0;
            yaw_velocity=0;
            return_begin=-1;
            mode_since=now;
        }
    } else {
        pose.x+=(target.x-pose.x)*blend;
        pose.y+=(target.y-pose.y)*blend;
        pose.radius+=(target.radius-pose.radius)*blend;
        if (mode==CONNECTING) {
            const float spin_speed=(float)(2*M_PI/6.4);
            float speed_delta=spin_speed-yaw_velocity;
            yaw_velocity+=fmaxf(-1.7f*dt,fminf(1.7f*dt,speed_delta));
            pose.yaw=atan2f(sinf(pose.yaw+yaw_velocity*dt),cosf(pose.yaw+yaw_velocity*dt));
        } else {
            float yaw_delta=atan2f(sinf(target.yaw-pose.yaw),cosf(target.yaw-pose.yaw));
            float yaw_step=fmaxf(-4.2f*dt,fminf(4.2f*dt,yaw_delta*blend));
            pose.yaw+=yaw_step;
            if (dt>0) yaw_velocity=yaw_step/dt;
        }
        pose.pitch+=(target.pitch-pose.pitch)*blend;
        pose.roll+=(target.roll-pose.roll)*blend;
        pose.eye_width+=(target.eye_width-pose.eye_width)*blend;
        pose.eye_height+=(target.eye_height-pose.eye_height)*blend;
    }
    previous_time=now;
    previous_mode=mode;

    if (mode==CONNECTING || return_begin>=0) {
        blink_start=-1;
        next_blink=now+1.6;
    } else if (now>=next_blink) {
        blink_start=now;
        /* Irregular, state-independent blink timing avoids synchronized loops. */
        next_blink=now+3.1+1.9*(.5+.5*sin(t*.83+1.2));
    }
    struct face_pose result=pose;
    double elapsed=now-blink_start;
    if (blink_start>=0 && elapsed>=0 && elapsed<.38) {
        /* 130 ms closure, 55 ms hold, 195 ms opening. Smoothstep keeps
           velocity zero at the closed eyelid and at each transition. */
        float progress=elapsed<.13?(float)(elapsed/.13)
            : elapsed<.185?1.f:1.f-(float)((elapsed-.185)/.195);
        progress=fmaxf(0,fminf(1,progress));
        float closure=progress*progress*(3-2*progress);
        result.blink=closure;
        result.eye_height=pose.eye_height+(6.5f-pose.eye_height)*closure;
        result.eye_width*=1+.035f*closure;
    }
    /* A full head always remains inside the left display region. */
    result.x=fmaxf(result.radius+12,fminf(488-result.radius,result.x));
    result.y=fmaxf(result.radius+12,fminf(468-result.radius,result.y));
    return result;
}

static void draw(struct display *d,int mode,double t) {
    float input=(mode==SPEAKING?atomic_load(&speaker_peak):atomic_load(&mic_peak))/32768.0f;
    float level=fminf(1,fmaxf(0,input*3.2f));
    struct face_pose pose=animate_face(mode,t,level);
    float cr=cosf(pose.roll),sr=sinf(pose.roll);
    float cp=cosf(pose.pitch),sp=sinf(pose.pitch);
    float cy=cosf(pose.yaw),sy=sinf(pose.yaw);
    refresh_dashboard(t,0);
    begin_frame(d);

    for (int y=0;y<HEIGHT;y++) for (int x=0;x<WIDTH;x++) {
        const unsigned char *base=dashboard_image.pixels[y][x];
        unsigned r=base[0],g=base[1],b=base[2];
        if (x<488) {
            float nx=(x-pose.x)/pose.radius,ny=(y-pose.y)/pose.radius;
            float q=nx*nx+ny*ny;
            if (q<1.012f) {
                /* World-space lighting stays fixed while the spherical head rotates. */
                float cover=fmaxf(0,fminf(1,(1.006f-q)*85));
                float nz=sqrtf(fmaxf(0,1-q));
                float diffuse=fmaxf(0,-.70f*nx-.24f*ny+.67f*nz);
                float highlight=fmaxf(0,-.42f*nx-.15f*ny+.89f*nz);
                float sheen=highlight*highlight;
                sheen*=sheen;
                float surface=174+68*diffuse+13*sheen;
                r=g=b=(unsigned)(base[0]*(1-cover)+surface*cover);

                /* Inverse roll, pitch and yaw map the view ray onto the actual sphere.
                   Eye capsules live on that surface and foreshorten with perspective. */
                float rx=cr*nx+sr*ny,ry=-sr*nx+cr*ny;
                float py=cp*ry+sp*nz,pz=-sp*ry+cp*nz;
                float fx=cy*rx-sy*pz,fz=sy*rx+cy*pz;
                if (q<.999f && fz>.04f) {
                    float local_x=fx*pose.radius;
                    float eye_x=local_x-(local_x<0?-53.0f:53.0f);
                    float eye_y=py*pose.radius+27.0f;
                    if (fabsf(eye_x)<pose.eye_width*.5f+8 &&
                            fabsf(eye_y)<pose.eye_height*.5f+8) {
                        float distance=eye_distance(eye_x,eye_y,pose.eye_width,pose.eye_height);
                        float opacity=fmaxf(0,fminf(1,.80f-distance));
                        float halo=fmaxf(0,1-fmaxf(distance,0)/8);
                        float shade=halo*halo*.10f*(1-pose.blink);
                        float visible=fmaxf(0,fminf(1,(fz-.04f)/.28f));
                        float darkness=(shade+(1-shade)*opacity)*visible;
                        r=(unsigned)(r*(1-darkness)+3*darkness);
                        g=(unsigned)(g*(1-darkness)+3*darkness);
                        b=(unsigned)(b*(1-darkness)+3*darkness);
                    }
                }
            }
        }
        unsigned nx=y, ny=WIDTH-1-x;
        uint32_t *pixel=(uint32_t *)(d->memory+(ny+d->draw_yoffset)*d->f.line_length+(nx+d->v.xoffset)*4);
        *pixel=rgb(&d->v,r,g,b);
    }
    present_frame(d);
}

/* Find the board's physical power/center key without assuming an event number. */
static int open_center_key(void) {
    for (int i=0;i<16;i++) {
        char path[32];
        snprintf(path,sizeof(path),"/dev/input/event%d",i);
        int fd=open(path,O_RDONLY|O_NONBLOCK);
        if (fd<0) continue;
        unsigned char bits[(KEY_MAX+8)/8]={0};
        if (ioctl(fd,EVIOCGBIT(EV_KEY,sizeof(bits)),bits)>=0 &&
            (bits[KEY_POWER/8] & (1u<<(KEY_POWER%8)))) {
            return fd;
        }
        close(fd);
    }
    return -1;
}

int main(void) {
    FILE *file=fopen("/etc/lx04/relay.token","r");
    if (!file || !fgets(token,sizeof(token),file)) return 1;
    fclose(file); token[strcspn(token,"\r\n")]=0;
    tls=SSL_CTX_new(TLS_client_method());
    if (!tls || !SSL_CTX_load_verify_locations(tls,"/etc/lx04/relay.crt",NULL)) return 1;
    SSL_CTX_set_verify(tls,SSL_VERIFY_PEER,NULL);
    SSL_CTX_set_min_proto_version(tls,TLS1_2_VERSION);
    struct display d;
    if (display_init(&d)) return 1;
    int touch=open("/dev/input/event2",O_RDONLY|O_NONBLOCK);
    int center_key=open_center_key();
    if (center_key<0) fprintf(stderr,"center key unavailable\n");
    int previous_mode=-1;
    double last_touch=0,last_button=0,last_dashboard=-10;
    for (;;) {
        atomic_store(&active,1);
        atomic_store(&state,CONNECTING);
        pthread_t mic,spk;
        if (pthread_create(&mic,NULL,mic_loop,NULL) || pthread_create(&spk,NULL,speaker_loop,NULL)) return 1;
        while (atomic_load(&active)) {
            struct input_event event;
            while (touch>=0 && read(touch,&event,sizeof(event))==sizeof(event)) {
                if ((event.type==EV_KEY && event.code==BTN_TOUCH && event.value==1) ||
                    (event.type==EV_ABS && event.code==ABS_MT_TRACKING_ID && event.value>=0)) {
                    double now=monotonic_time();
                    if (now-last_touch>.7) { atomic_store(&tapped,1); last_touch=now; }
                }
            }
            while (center_key>=0 && read(center_key,&event,sizeof(event))==sizeof(event)) {
                if (event.type==EV_KEY && event.code==KEY_POWER && event.value==1) {
                    double now=monotonic_time();
                    if (now-last_button>.25) { atomic_store(&button_pressed,1); last_button=now; }
                }
            }
            int mode=atomic_load(&state);
            if (mode!=previous_mode) {
                brightness(is_standby(mode)?55:85);
                last_dashboard=-10;
                previous_mode=mode;
            }
            double now=monotonic_time();
            if (is_standby(mode)) {
                if (now-last_dashboard>=1) {
                    draw_dashboard(&d,now);
                    last_dashboard=now;
                }
            } else if (!draw_card(&d,now)) draw(&d,mode,now);
            usleep(is_standby(mode)?100000:66667);
        }
        int fd=atomic_load(&mic_fd); if (fd>=0) shutdown(fd,SHUT_RDWR);
        fd=atomic_load(&speaker_fd); if (fd>=0) shutdown(fd,SHUT_RDWR);
        pthread_join(mic,NULL); pthread_join(spk,NULL);
        clear_card();
        brightness(55); previous_mode=OFFLINE;
        draw(&d,OFFLINE,monotonic_time());
        sleep(3);
    }
}
