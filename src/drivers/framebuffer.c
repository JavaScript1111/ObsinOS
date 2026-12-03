#include "../include/drivers.h"
#include "../include/hal.h"
#include "../include/rtl.h"

static FB_INFO g_fb;

void DrvFbInit(struct limine_framebuffer* fb) {
    if (!fb) return;
    g_fb.address = (uint32_t*)fb->address;
    g_fb.width   = (uint32_t)fb->width;
    g_fb.height  = (uint32_t)fb->height;
    g_fb.pitch   = (uint32_t)(fb->pitch / 4);
    g_fb.bpp     = fb->bpp;

    HalPrintf("[DRV] Framebuffer initialized: %ux%u (%u bpp)\n",
              g_fb.width, g_fb.height, g_fb.bpp);
}

FB_INFO* DrvFbGetInfo(void) {
    return &g_fb;
}

void DrvFbPutPixel(uint32_t x, uint32_t y, uint32_t color) {
    if (x < g_fb.width && y < g_fb.height && g_fb.address) {
        g_fb.address[y * g_fb.pitch + x] = color;
    }
}

void DrvFbBlitRect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint32_t* pixels) {
    if (!g_fb.address || !pixels || x >= g_fb.width || y >= g_fb.height) return;

    uint32_t copy_w = w;
    uint32_t copy_h = h;
    if (copy_w > g_fb.width - x) copy_w = g_fb.width - x;
    if (copy_h > g_fb.height - y) copy_h = g_fb.height - y;
    if (copy_w == 0 || copy_h == 0) return;

    /* Full-width, tightly packed refreshes can be copied in one large burst. */
    if (x == 0 && w == g_fb.width && g_fb.pitch == g_fb.width && copy_h == h) {
        memcpy(&g_fb.address[y * g_fb.pitch], pixels,
               (size_t)copy_w * copy_h * sizeof(uint32_t));
        return;
    }

    /* LVGL supplies tightly packed rows; respect the framebuffer's pitch. */
    for (uint32_t row = 0; row < copy_h; row++) {
        uint32_t* dst = &g_fb.address[(y + row) * g_fb.pitch + x];
        const uint32_t* src = &pixels[(size_t)row * w];
        memcpy(dst, src, (size_t)copy_w * sizeof(uint32_t));
    }
}
