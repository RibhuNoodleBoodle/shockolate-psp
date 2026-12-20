#include <stdlib.h>
#include <string.h>

#include "InitMac.h"
#include "Shock.h"
#include "ShockBitmap.h"
#include "2d.h"

SDL_Surface *drawSurface = NULL;
SDL_Surface *offscreenDrawSurface = NULL;

static SDL_Surface s_draw_surf;
static SDL_Surface s_offscreen_surf;
static uint8_t s_draw_pixels[640 * 480] __attribute__((aligned(64)));
static uint8_t s_offscreen_pixels[640 * 480] __attribute__((aligned(64)));

void ChangeScreenSize(int width, int height) {
    if (width <= 0 || height <= 0 || width > 640 || height > 480) {
        return;
    }
    if (gScreenWide == width && gScreenHigh == height && drawSurface != NULL) {
        return;
    }

    INFO("ChangeScreenSize %d x %d", width, height);
    SetupOffscreenBitmaps(width, height);
    gScreenWide = width;
    gScreenHigh = height;
}

void SetupOffscreenBitmaps(int width, int height) {
    if (width <= 0 || height <= 0 || width > 640 || height > 480) {
        return;
    }

    memset(&s_draw_surf, 0, sizeof(s_draw_surf));
    s_draw_surf.w = width;
    s_draw_surf.h = height;
    s_draw_surf.pitch = width;
    s_draw_surf.pixels = s_draw_pixels;
    memset(s_draw_pixels, 0, (size_t)width * (size_t)height);
    drawSurface = &s_draw_surf;

    memset(&s_offscreen_surf, 0, sizeof(s_offscreen_surf));
    s_offscreen_surf.w = width;
    s_offscreen_surf.h = height;
    s_offscreen_surf.pitch = width;
    s_offscreen_surf.pixels = s_offscreen_pixels;
    memset(s_offscreen_pixels, 0, (size_t)width * (size_t)height);
    offscreenDrawSurface = &s_offscreen_surf;

    gScreenWide = width;
    gScreenHigh = height;
    gScreenRowbytes = width;
    gScreenAddress = (intptr_t *)s_draw_pixels;
    grd_mode_cap.vbase = (uchar *)gScreenAddress;
}
