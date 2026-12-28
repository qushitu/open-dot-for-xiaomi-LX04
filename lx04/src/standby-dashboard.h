/* A native monochrome dot-matrix clock with a small red centre marker. */
#ifndef LX04_STANDBY_DASHBOARD_H
#define LX04_STANDBY_DASHBOARD_H
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DASH_WIDTH 800
#define DASH_HEIGHT 480
#define DASH_TEMP_UNKNOWN 32767
#define DASH_PI 3.14159265358979323846
struct dashboard_frame { unsigned char pixels[DASH_HEIGHT][DASH_WIDTH][3]; };

static void dash_dot(struct dashboard_frame *f,float x,float y,float radius,
                     unsigned char red,unsigned char green,unsigned char blue) {
    for (int j=(int)floorf(y-radius-1);j<=(int)ceilf(y+radius+1);j++) {
        if (j<0 || j>=DASH_HEIGHT) continue;
        for (int i=(int)floorf(x-radius-1);i<=(int)ceilf(x+radius+1);i++) {
            if (i<0 || i>=DASH_WIDTH) continue;
            float distance=hypotf(i-x,j-y);
            float coverage=fmaxf(0,fminf(1,radius+.5f-distance));
            unsigned char *p=f->pixels[j][i];
            p[0]=(unsigned char)(p[0]*(1-coverage)+red*coverage);
            p[1]=(unsigned char)(p[1]*(1-coverage)+green*coverage);
            p[2]=(unsigned char)(p[2]*(1-coverage)+blue*coverage);
        }
    }
}

struct dash_glyph { char character; unsigned char rows[7]; };
static const struct dash_glyph dash_font[] = {
    {'0',{14,17,17,17,17,17,14}}, {'1',{4,12,4,4,4,4,14}},
    {'2',{14,17,1,2,4,8,31}}, {'3',{30,1,1,14,1,1,30}},
    {'4',{2,6,10,18,31,2,2}}, {'5',{31,16,16,30,1,1,30}},
    {'6',{14,16,16,30,17,17,14}}, {'7',{31,1,2,4,8,8,8}},
    {'8',{14,17,17,14,17,17,14}}, {'9',{14,17,17,15,1,1,14}},
    {':',{0,4,4,0,4,4,0}}, {'-',{0,0,0,31,0,0,0}},
    {'*',{6,9,9,6,0,0,0}}, {'A',{14,17,17,31,17,17,17}},
    {'B',{30,17,17,30,17,17,30}}, {'C',{14,17,16,16,16,17,14}},
    {'D',{30,17,17,17,17,17,30}}, {'E',{31,16,16,30,16,16,31}},
    {'F',{31,16,16,30,16,16,16}}, {'G',{14,17,16,23,17,17,15}},
    {'H',{17,17,17,31,17,17,17}}, {'I',{14,4,4,4,4,4,14}},
    {'J',{7,2,2,2,2,18,12}}, {'L',{16,16,16,16,16,16,31}},
    {'M',{17,27,21,21,17,17,17}}, {'N',{17,25,21,19,17,17,17}},
    {'O',{14,17,17,17,17,17,14}}, {'P',{30,17,17,30,16,16,16}},
    {'R',{30,17,17,30,20,18,17}}, {'S',{15,16,16,14,1,1,30}},
    {'T',{31,4,4,4,4,4,4}}, {'U',{17,17,17,17,17,17,14}},
    {'V',{17,17,17,17,17,10,4}}, {'W',{17,17,17,21,21,27,17}},
    {'Y',{17,17,10,4,4,4,4}}
};
static void dash_text(struct dashboard_frame *f,const char *text,int x,int y,int spacing,unsigned char brightness) {
    while (*text) {
        for (size_t n=0;n<sizeof(dash_font)/sizeof(dash_font[0]);n++) {
            if (dash_font[n].character!=*text) continue;
            for (int row=0;row<7;row++) for (int col=0;col<5;col++)
                if (dash_font[n].rows[row]&(1<<(4-col)))
                    dash_dot(f,x+col*spacing,y+row*spacing,spacing*.29f,brightness,brightness,brightness);
            break;
        }
        x+=spacing*6;
        text++;
    }
}

static void dash_weather(struct dashboard_frame *f,int temperature,unsigned icon) {
    /* Weather glyphs use the same dot grid as the clock hands. */
    for (int y=0;y<9;y++) for (int x=0;x<13;x++) {
        float dx=x-6,dy=y-4;
        int lit=0;
        if (icon==1) {
            float r=hypotf(dx,dy);
            lit=(r>=2.0f && r<=3.1f) || (r>=3.8f && r<=4.5f &&
                (x==6 || y==4 || abs(x-6)==abs(y-4)));
        } else if (icon==2 || icon==3) {
            lit=(hypotf(x-4,y-4)<3.2f || hypotf(x-8,y-3)<3.4f ||
                 hypotf(x-10,y-5)<2.1f) && y<=6;
            if (icon==3 && y>=7 && (x==3 || x==6 || x==9)) lit=1;
        }
        if (lit) dash_dot(f,523+x*6,105+y*6,1.8f,170,170,170);
    }
    char temp[12];
    if (temperature==DASH_TEMP_UNKNOWN) snprintf(temp,sizeof(temp),"--*");
    else snprintf(temp,sizeof(temp),"%d*",temperature);
    dash_text(f,temp,618,111,7,208);
}

static void render_dashboard(struct dashboard_frame *f,time_t local_seconds,int temperature,unsigned icon,int dial) {
    memset(f,0,sizeof(*f));
    struct tm civil={0};
    gmtime_r(&local_seconds,&civil);
    const float cx=254,cy=240,edge=209;
    float minute=(civil.tm_min+civil.tm_sec/60.0f)*(float)(DASH_PI/30.0);
    float hour=((civil.tm_hour%12)+civil.tm_min/60.0f)*(float)(DASH_PI/6.0);
    /* The dim ring gap is the seconds indicator: one revolution per minute. */
    float second=civil.tm_sec*(float)(DASH_PI/30.0);
    if (dial) {
    for (int ring=0;ring<720;ring++) {
        float angle=ring*(float)(DASH_PI/360.0);
        float gap=fabsf(atan2f(sinf(angle-second),cosf(angle-second)));
        unsigned char value=gap<.27f?34:213;
        dash_dot(f,cx+edge*sinf(angle),cy-edge*cosf(angle),3.4f,value,value,value);
    }
    for (int radius=32;radius<=184;radius+=11) {
        int count=(int)roundf((float)(2*DASH_PI)*radius/10.0f);
        for (int n=0;n<count;n++) {
            float angle=n*(float)(2*DASH_PI)/count;
            float dx=radius*sinf(angle),dy=-radius*cosf(angle);
            float min_along=dx*sinf(minute)-dy*cosf(minute);
            float min_across=fabsf(dx*cosf(minute)+dy*sinf(minute));
            float hr_along=dx*sinf(hour)-dy*cosf(hour);
            float hr_across=fabsf(dx*cosf(hour)+dy*sinf(hour));
            int hand=(min_along>22 && min_along<172 && min_across<10) ||
                     (hr_along>22 && hr_along<101 && hr_across<15);
            unsigned char shade=hand?241:(unsigned char)(28+radius/15);
            dash_dot(f,cx+dx,cy+dy,hand?3.75f:2.0f,shade,shade,shade);
        }
    }
    dash_dot(f,cx,cy,12,165,22,25);
    dash_dot(f,cx,cy,8.2f,242,43,45);
    }
    dash_weather(f,temperature,icon);
    char clock[8],weekday[8],date[16];
    if (local_seconds<1700000000) {
        strcpy(clock,"--:--");strcpy(weekday,"---");strcpy(date,"-- ---");
    } else {
        static const char *days[]={"SUN","MON","TUE","WED","THU","FRI","SAT"};
        static const char *months[]={"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};
        snprintf(clock,sizeof(clock),"%02d:%02d",civil.tm_hour,civil.tm_min);
        snprintf(weekday,sizeof(weekday),"%s",days[civil.tm_wday]);
        snprintf(date,sizeof(date),"%02d %s",civil.tm_mday,months[civil.tm_mon]);
    }
    dash_text(f,clock,518,208,8,242);
    dash_text(f,weekday,520,322,6,187);
    dash_text(f,date,520,374,6,166);
}
#endif
