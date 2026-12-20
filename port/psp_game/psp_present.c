#include "profile.h"
#include "port/frame.h"
#include "port/psp/ge.h"

#include <stdio.h>
#include <string.h>

#ifdef __PSP__
#include <pspgu.h>
#include <pspkernel.h>
#endif

typedef struct GeVertexTex2D {
    uint16_t u;
    uint16_t v;
    int16_t x;
    int16_t y;
    int16_t z;
} GeVertexTex2D;

static uint8_t g_ge_present_list[PORT_GE_DEFAULT_LIST_BYTES] __attribute__((aligned(64)));
// 1 MiB staging buffer so 640x480 T8 (256KiB + 64KiB strips) or 2 strips never overwrite in-flight GE reads.
static uint8_t g_staging_tex[PORT_FRAME_STRIP_MAX_W * 512u * 4u] __attribute__((aligned(64)));
static uint32_t g_clut_abgr[PORT_FRAME_PALETTE_COLORS] __attribute__((aligned(64)));

static PortGe g_present_ge;
static bool g_present_initialized = false;
static bool g_present_allow_t8 = true;
static uint32_t g_last_clut_gen = 0;

void port_palette_set_rgb(PortPalette256 *pal, int index, int count, const uint8_t *rgb,
                          bool use_cutscene_palette) {
    if (pal == NULL || rgb == NULL || index < 0 || count <= 0 ||
        index + count > (int)PORT_FRAME_PALETTE_COLORS) {
        return;
    }
    for (int i = 0; i < count; i++) {
        uint8_t r = rgb[i * 3 + 0];
        uint8_t g = rgb[i * 3 + 1];
        uint8_t b = rgb[i * 3 + 2];
        pal->abgr[index + i] = 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
    }
    pal->use_cutscene_palette = use_cutscene_palette;
    if (!use_cutscene_palette) {
        pal->abgr[255] = 0xFF000000u;
    }
    pal->generation++;
}

static uint16_t abgr8888_to_5551(uint32_t abgr) {
    uint16_t r = (uint16_t)((abgr & 0xFFu) >> 3);
    uint16_t g = (uint16_t)(((abgr >> 8) & 0xFFu) >> 3);
    uint16_t b = (uint16_t)(((abgr >> 16) & 0xFFu) >> 3);
    return (uint16_t)(0x8000u | (b << 10) | (g << 5) | r);
}

static int next_pow2(int v) {
    int p = 1;
    while (p < v && p < 512) {
        p <<= 1;
    }
    return p;
}

int port_present_init(bool allow_t8) {
    if (g_present_initialized) {
        return PORT_FRAME_OK;
    }
    PortGeConfig cfg;
    cfg.list_buf = g_ge_present_list;
    cfg.list_bytes = sizeof(g_ge_present_list);
    cfg.wait_vblank = true;
    int rc = port_ge_init(&g_present_ge, &cfg);
    if (rc != PORT_GE_OK) {
        return PORT_FRAME_ERR_GE;
    }
    g_present_allow_t8 = allow_t8;
    g_last_clut_gen = 0;
    g_present_initialized = true;
    return PORT_FRAME_OK;
}

void port_present_shutdown(void) {
    if (!g_present_initialized) {
        return;
    }
    port_ge_shutdown(&g_present_ge);
    g_last_clut_gen = 0;
    g_present_initialized = false;
}

int port_present_frame(const PortIndexedFrame *frame, const PortPalette256 *pal, bool force_cpu16,
                       PortFrameStats *out_stats) {
    if (!g_present_initialized || frame == NULL || pal == NULL || frame->pixels == NULL ||
        frame->width <= 0 || frame->height <= 0 || frame->pitch < frame->width ||
        frame->width > PORT_FRAME_MAX_W || frame->height > PORT_FRAME_MAX_H) {
        return PORT_FRAME_ERR_GE;
    }

    uint32_t start = profile_now();
    PortViewport vp;
    vp.screen_w = PORT_GE_SCREEN_W;
    vp.screen_h = PORT_GE_SCREEN_H;
    vp.canvas_w = frame->width;
    vp.canvas_h = frame->height;
    vp.dst_x = 0;
    vp.dst_y = 0;
    vp.dst_w = PORT_GE_SCREEN_W;
    vp.dst_h = PORT_GE_SCREEN_H;

    bool use_t8 = g_present_allow_t8 && !force_cpu16;
    PortPresentMode mode = use_t8 ? PORT_PRESENT_MODE_T8_CLUT : PORT_PRESENT_MODE_CPU16_FALLBACK;

    for (size_t i = 0; i < PORT_FRAME_PALETTE_COLORS; i++) {
        g_clut_abgr[i] = pal->abgr[i];
    }
    if (!pal->use_cutscene_palette) {
        g_clut_abgr[255] = 0xFF000000u;
    }

    if (port_ge_begin(&g_present_ge, 0xFF000000u) != PORT_GE_OK) {
        return PORT_FRAME_ERR_GE;
    }

    int tex_h = next_pow2(frame->height);
    if (tex_h < 16) tex_h = 16;

    uint32_t strips = 0;
    size_t stage_off = 0;

#ifdef __PSP__
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);

    if (mode == PORT_PRESENT_MODE_T8_CLUT) {
        if (g_last_clut_gen == 0u || g_last_clut_gen != pal->generation) {
            sceKernelDcacheWritebackRange(g_clut_abgr, sizeof(g_clut_abgr));
            sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
            sceGuClutLoad(PORT_FRAME_PALETTE_COLORS / 8u, g_clut_abgr);
            g_last_clut_gen = pal->generation;
        }
        sceGuTexMode(GU_PSM_T8, 0, 0, 0);
    } else {
        g_last_clut_gen = 0u;
        sceGuTexMode(GU_PSM_5551, 0, 0, 0);
    }
#else
    g_last_clut_gen = (mode == PORT_PRESENT_MODE_T8_CLUT) ? pal->generation : 0u;
#endif

    int x_off = 0;
    while (x_off < frame->width) {
        int strip_w = frame->width - x_off;
        if (strip_w > PORT_FRAME_STRIP_MAX_W) {
            strip_w = PORT_FRAME_STRIP_MAX_W;
        }
        int tex_w = next_pow2(strip_w);
        if (tex_w < 16) tex_w = 16;

        size_t bytes_per_px = (mode == PORT_PRESENT_MODE_T8_CLUT) ? 1u : 2u;
        size_t tex_bytes = (size_t)tex_w * (size_t)tex_h * bytes_per_px;
        if (stage_off + tex_bytes > sizeof(g_staging_tex)) {
            stage_off = 0;
        }
        uint8_t *tex_ptr = g_staging_tex + stage_off;

        if (mode == PORT_PRESENT_MODE_T8_CLUT) {
            for (int y = 0; y < frame->height; y++) {
                const uint8_t *src_row = frame->pixels + (size_t)y * (size_t)frame->pitch + (size_t)x_off;
                uint8_t *dst_row = tex_ptr + (size_t)y * (size_t)tex_w;
                memcpy(dst_row, src_row, (size_t)strip_w);
            }
#ifdef __PSP__
            size_t wb_bytes = ((size_t)tex_w * (size_t)frame->height + 63u) & ~(size_t)63u;
            sceKernelDcacheWritebackRange(tex_ptr, wb_bytes);
            sceGuTexImage(0, tex_w, tex_h, tex_w, tex_ptr);
#endif
        } else {
            uint16_t *staging16 = (uint16_t *)tex_ptr;
            for (int y = 0; y < frame->height; y++) {
                const uint8_t *src_row = frame->pixels + (size_t)y * (size_t)frame->pitch + (size_t)x_off;
                uint16_t *dst_row = staging16 + (size_t)y * (size_t)tex_w;
                for (int x = 0; x < strip_w; x++) {
                    dst_row[x] = abgr8888_to_5551(g_clut_abgr[src_row[x]]);
                }
            }
#ifdef __PSP__
            size_t wb_bytes = ((size_t)tex_w * (size_t)frame->height * 2u + 63u) & ~(size_t)63u;
            sceKernelDcacheWritebackRange(tex_ptr, wb_bytes);
            sceGuTexImage(0, tex_w, tex_h, tex_w, tex_ptr);
#endif
        }

        stage_off = (stage_off + (size_t)tex_w * (size_t)tex_h * bytes_per_px + 63u) & ~(size_t)63u;

        int16_t sx0 = (int16_t)(vp.dst_x + (x_off * vp.dst_w) / frame->width);
        int16_t sx1 = (int16_t)(vp.dst_x + ((x_off + strip_w) * vp.dst_w) / frame->width);
        int16_t sy0 = (int16_t)vp.dst_y;
        int16_t sy1 = (int16_t)(vp.dst_y + vp.dst_h);

#ifdef __PSP__
        sceGuTexFlush();
        GeVertexTex2D *v = (GeVertexTex2D *)sceGuGetMemory(2 * sizeof(GeVertexTex2D));
        v[0].u = 0;
        v[0].v = 0;
        v[0].x = sx0;
        v[0].y = sy0;
        v[0].z = 0;
        v[1].u = (uint16_t)strip_w;
        v[1].v = (uint16_t)frame->height;
        v[1].x = sx1;
        v[1].y = sy1;
        v[1].z = 0;
        sceKernelDcacheWritebackRange((const void *)(((uintptr_t)v) & ~(uintptr_t)63u), 128u);
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, v);
#else
        (void)sx0;
        (void)sx1;
        (void)sy0;
        (void)sy1;
#endif
        strips++;
        x_off += strip_w;
    }

#ifdef __PSP__
    sceGuDisable(GU_TEXTURE_2D);
    profile_overlay();
#endif

    if (port_ge_finish(&g_present_ge) != PORT_GE_OK)
        return PORT_FRAME_ERR_GE;
    profile_add(PROF_SUBMIT, start);
    start = profile_now();
    if (port_ge_fence(&g_present_ge) != PORT_GE_OK)
        return PORT_FRAME_ERR_GE;
    profile_add(PROF_FENCE, start);
    start = profile_now();
    if (port_ge_swap(&g_present_ge) != PORT_GE_OK)
        return PORT_FRAME_ERR_GE;
    profile_add(PROF_SWAP, start);

    if (out_stats != NULL) {
        out_stats->strips_drawn = strips;
        out_stats->active_mode = mode;
        out_stats->viewport = vp;
    }
    return PORT_FRAME_OK;
}
