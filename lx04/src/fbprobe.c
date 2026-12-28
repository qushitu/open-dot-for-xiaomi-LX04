#include <fcntl.h>
#include <linux/fb.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

static uint32_t color(const struct fb_var_screeninfo *v, unsigned r, unsigned g, unsigned b) {
    uint32_t pixel = 0;
    pixel |= ((r * ((1u << v->red.length) - 1)) / 255u) << v->red.offset;
    pixel |= ((g * ((1u << v->green.length) - 1)) / 255u) << v->green.offset;
    pixel |= ((b * ((1u << v->blue.length) - 1)) / 255u) << v->blue.offset;
    if (v->transp.length) pixel |= ((1u << v->transp.length) - 1) << v->transp.offset;
    return pixel;
}

int main(void) {
    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) fd = open("/dev/graphics/fb0", O_RDWR);
    if (fd < 0) { perror("Framebuffer"); return 1; }

    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f)) {
        perror("Framebuffer info"); close(fd); return 1;
    }
    printf("Framebuffer: %ux%u virtual=%ux%u offset=%u,%u bpp=%u stride=%u\n",
        v.xres, v.yres, v.xres_virtual, v.yres_virtual, v.xoffset, v.yoffset,
        v.bits_per_pixel, f.line_length);
    if (v.bits_per_pixel != 32 || !f.smem_len ||
        (uint64_t)(v.yoffset + v.yres) * f.line_length > f.smem_len) {
        fprintf(stderr, "Unsupported framebuffer layout\n"); close(fd); return 1;
    }
    uint8_t *fb = mmap(NULL, f.smem_len, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { perror("mmap"); close(fd); return 1; }
    ioctl(fd, FBIOBLANK, FB_BLANK_UNBLANK);
    for (unsigned y=0; y<v.yres; ++y) {
        uint32_t *row = (uint32_t *)(fb + (y+v.yoffset)*f.line_length + v.xoffset*4);
        for (unsigned x=0; x<v.xres; ++x) {
            unsigned band = (3*y)/v.yres;
            row[x] = band == 0 ? color(&v, 22, 40, 80) :
                     band == 1 ? color(&v, 0, 160, 110) : color(&v, 235, 240, 245);
        }
    }
    msync(fb, f.smem_len, MS_SYNC);
    v.activate=FB_ACTIVATE_NOW;
    ioctl(fd, FBIOPAN_DISPLAY, &v);
    munmap(fb, f.smem_len);
    close(fd);
    return 0;
}
