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
// Single staging buffer (512x512x2 = 512 KB) shared between T8 (uses up to 256 KB) and CPU16 fallback.
static uint8_t g_staging_tex[PORT_FRAME_STRIP_MAX_W * 512u * 2u] __attribute__((aligned(64)));
static uint32_t g_clut_abgr[PORT_FRAME_PALETTE_COLORS] __attribute__((aligned(64)));

static PortGe g_present_ge;
static bool g_present_initialized = false;
static bool g_present_allow_t8 = true;
static uint32_t g_last_clut_gen = 0;

static uint32_t crc32_update(uint32_t crc, const uint8_t *buf, size_t len) {
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

uint32_t port_frame_crc32(const void *data, size_t len) {
    if (data == NULL || len == 0) {
        return 0u;
    }
    return crc32_update(0u, (const uint8_t *)data, len);
}

uint32_t port_frame_indexed_crc32(const PortIndexedFrame *frame) {
    if (frame == NULL || frame->pixels == NULL || frame->width <= 0 || frame->height <= 0 ||
        frame->pitch < frame->width) {
        return 0u;
    }
    uint32_t crc = 0u;
    for (int y = 0; y < frame->height; y++) {
        const uint8_t *row = frame->pixels + (size_t)y * (size_t)frame->pitch;
        crc = crc32_update(crc, row, (size_t)frame->width);
    }
    return crc;
}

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
    PortGeConfig cfg = {g_ge_present_list, sizeof(g_ge_present_list), false};
    int rc = port_ge_init(&g_present_ge, &cfg);
    if (rc != PORT_GE_OK) {
        return PORT_FRAME_ERR_GE;
    }
    g_present_allow_t8 = allow_t8;
    g_last_clut_gen = 0u;
    g_present_initialized = true;
    return PORT_FRAME_OK;
}

void port_present_shutdown(void) {
    if (!g_present_initialized) {
        return;
    }
    port_ge_shutdown(&g_present_ge);
    g_present_initialized = false;
    g_last_clut_gen = 0u;
}

static int validate_frame(const PortIndexedFrame *frame, const PortPalette256 *pal) {
    if (frame == NULL || pal == NULL || frame->pixels == NULL) {
        return PORT_FRAME_ERR_INVALID;
    }
    if (frame->width <= 0 || frame->width > PORT_FRAME_MAX_W ||
        frame->height <= 0 || frame->height > PORT_FRAME_MAX_H) {
        return PORT_FRAME_ERR_UNSUPPORTED_DIM;
    }
    if (frame->pitch < frame->width || frame->pitch > PORT_FRAME_MAX_PITCH) {
        return PORT_FRAME_ERR_INVALID_PITCH;
    }
    return PORT_FRAME_OK;
}

int port_present_frame(const PortIndexedFrame *frame, const PortPalette256 *pal, bool force_cpu16,
                       PortFrameStats *out_stats) {
    if (!g_present_initialized) {
        return PORT_FRAME_ERR_GE;
    }
    int vrc = validate_frame(frame, pal);
    if (vrc != PORT_FRAME_OK) {
        return vrc;
    }

    PortViewport vp;
    port_viewport_init(&vp, PORT_GE_SCREEN_W, PORT_GE_SCREEN_H, frame->width, frame->height);

    bool use_t8 = g_present_allow_t8 && !force_cpu16;
    PortPresentMode mode = use_t8 ? PORT_PRESENT_MODE_T8_CLUT : PORT_PRESENT_MODE_CPU16_FALLBACK;

    // Prepare effective CLUT respecting index 255 rule
    for (size_t i = 0; i < PORT_FRAME_PALETTE_COLORS; i++) {
        g_clut_abgr[i] = pal->abgr[i];
    }
    if (!pal->use_cutscene_palette) {
        g_clut_abgr[255] = 0xFF000000u;
    }

    uint32_t idx_crc = port_frame_indexed_crc32(frame);
    uint32_t pal_crc = port_frame_crc32(g_clut_abgr, sizeof(g_clut_abgr));
    uint32_t pres_crc = 0u;

    if (mode == PORT_PRESENT_MODE_T8_CLUT) {
        // Presented RGBA CRC derived from indexed pixels + effective CLUT
        for (int y = 0; y < frame->height; y++) {
            const uint8_t *row = frame->pixels + (size_t)y * (size_t)frame->pitch;
            for (int x = 0; x < frame->width; x++) {
                uint32_t c = g_clut_abgr[row[x]];
                pres_crc = crc32_update(pres_crc, (const uint8_t *)&c, sizeof(c));
            }
        }
    } else {
        for (int y = 0; y < frame->height; y++) {
            const uint8_t *row = frame->pixels + (size_t)y * (size_t)frame->pitch;
            for (int x = 0; x < frame->width; x++) {
                uint16_t c16 = abgr8888_to_5551(g_clut_abgr[row[x]]);
                pres_crc = crc32_update(pres_crc, (const uint8_t *)&c16, sizeof(c16));
            }
        }
    }

    if (port_ge_begin(&g_present_ge, 0xFF000000u) != PORT_GE_OK) {
        return PORT_FRAME_ERR_GE;
    }

    int tex_h = next_pow2(frame->height);
    if (tex_h < 16) tex_h = 16;

    uint32_t strips = 0;

#ifdef __PSP__
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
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

        if (mode == PORT_PRESENT_MODE_T8_CLUT) {
            for (int y = 0; y < frame->height; y++) {
                const uint8_t *src_row = frame->pixels + (size_t)y * (size_t)frame->pitch + (size_t)x_off;
                uint8_t *dst_row = g_staging_tex + (size_t)y * (size_t)tex_w;
                memcpy(dst_row, src_row, (size_t)strip_w);
            }
#ifdef __PSP__
            sceKernelDcacheWritebackRange(g_staging_tex, (size_t)tex_w * (size_t)frame->height);
            sceGuTexImage(0, tex_w, tex_h, tex_w, g_staging_tex);
#endif
        } else {
            uint16_t *staging16 = (uint16_t *)g_staging_tex;
            for (int y = 0; y < frame->height; y++) {
                const uint8_t *src_row = frame->pixels + (size_t)y * (size_t)frame->pitch + (size_t)x_off;
                uint16_t *dst_row = staging16 + (size_t)y * (size_t)tex_w;
                for (int x = 0; x < strip_w; x++) {
                    dst_row[x] = abgr8888_to_5551(g_clut_abgr[src_row[x]]);
                }
            }
#ifdef __PSP__
            sceKernelDcacheWritebackRange(g_staging_tex, (size_t)tex_w * (size_t)frame->height * 2u);
            sceGuTexImage(0, tex_w, tex_h, tex_w, g_staging_tex);
#endif
        }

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
        sceKernelDcacheWritebackRange(v, 2 * sizeof(GeVertexTex2D));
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
#endif

    if (port_ge_finish(&g_present_ge) != PORT_GE_OK ||
        port_ge_fence(&g_present_ge) != PORT_GE_OK ||
        port_ge_swap(&g_present_ge) != PORT_GE_OK) {
        return PORT_FRAME_ERR_GE;
    }

    if (out_stats != NULL) {
        out_stats->indexed_crc32 = idx_crc;
        out_stats->palette_crc32 = pal_crc;
        out_stats->presented_crc32 = pres_crc;
        out_stats->strips_drawn = strips;
        out_stats->active_mode = mode;
        out_stats->viewport = vp;
    }
    return PORT_FRAME_OK;
}

// --- Self-test: padded checkerboard, palette-only fade, index 255, invalid pitch, CPU16 fallback, 640x480 strips ---

int port_present_run_self_test(char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap == 0) {
        return -1;
    }

    static uint8_t padded_fb[200 * 384];
    for (int y = 0; y < 200; y++) {
        uint8_t *row = padded_fb + y * 384;
        for (int x = 0; x < 320; x++) {
            int cell = ((x >> 4) + (y >> 4)) & 1;
            row[x] = (x == 319 && y == 199) ? 255u : (uint8_t)(cell ? 1u : 2u);
        }
        // Fill right-side pitch padding with changing junk that MUST NOT affect indexed CRC
        for (int x = 320; x < 384; x++) {
            row[x] = (uint8_t)((x ^ y) & 0xFF);
        }
    }

    PortPalette256 pal;
    memset(&pal, 0, sizeof(pal));
    uint8_t rgb[256 * 3];
    for (int i = 0; i < 256; i++) {
        rgb[i * 3 + 0] = (uint8_t)i;
        rgb[i * 3 + 1] = (uint8_t)(255 - i);
        rgb[i * 3 + 2] = (uint8_t)((i * 3) & 0xFF);
    }
    rgb[1 * 3 + 0] = 0xE0; rgb[1 * 3 + 1] = 0xA0; rgb[1 * 3 + 2] = 0x20;
    rgb[2 * 3 + 0] = 0x10; rgb[2 * 3 + 1] = 0x30; rgb[2 * 3 + 2] = 0x90;
    rgb[255 * 3 + 0] = 0xFF; rgb[255 * 3 + 1] = 0x00; rgb[255 * 3 + 2] = 0x80;
    port_palette_set_rgb(&pal, 0, 256, rgb, false);

    if (port_present_init(true) != PORT_FRAME_OK) {
        snprintf(out_buf, out_cap, "PRESENT_ERR: init failed\n");
        return -2;
    }

    // 1. Padded checkerboard (320x200, pitch=384) with index 255 forced black (!use_cutscene_palette)
    PortIndexedFrame f1 = {padded_fb, 320, 200, 384, 1u, pal.generation};
    PortFrameStats st1;
    if (port_present_frame(&f1, &pal, false, &st1) != PORT_FRAME_OK) {
        port_present_shutdown();
        snprintf(out_buf, out_cap, "PRESENT_ERR: f1 failed\n");
        return -3;
    }

    // 2. Palette-only fade (same pixels, dimmed palette) -> palette_crc & presented_crc must change
    uint8_t rgb_dim[256 * 3];
    for (size_t i = 0; i < sizeof(rgb_dim); i++) {
        rgb_dim[i] = (uint8_t)(rgb[i] >> 1);
    }
    port_palette_set_rgb(&pal, 0, 256, rgb_dim, false);
    PortIndexedFrame f2 = {padded_fb, 320, 200, 384, 1u, pal.generation};
    PortFrameStats st2;
    if (port_present_frame(&f2, &pal, false, &st2) != PORT_FRAME_OK ||
        st2.indexed_crc32 != st1.indexed_crc32 ||
        st2.palette_crc32 == st1.palette_crc32 ||
        st2.presented_crc32 == st1.presented_crc32) {
        port_present_shutdown();
        snprintf(out_buf, out_cap, "PRESENT_ERR: palette-only fade mismatch\n");
        return -4;
    }

    // 3. Cutscene palette enables index 255 color -> presented_crc must change
    port_palette_set_rgb(&pal, 0, 256, rgb_dim, true);
    PortIndexedFrame f3 = {padded_fb, 320, 200, 384, 1u, pal.generation};
    PortFrameStats st3;
    if (port_present_frame(&f3, &pal, false, &st3) != PORT_FRAME_OK ||
        st3.presented_crc32 == st2.presented_crc32) {
        port_present_shutdown();
        snprintf(out_buf, out_cap, "PRESENT_ERR: index 255 cutscene toggle failed\n");
        return -5;
    }

    // 4. Invalid pitch rejection
    PortIndexedFrame bad_pitch = {padded_fb, 320, 200, 256, 2u, pal.generation};
    int rc_bad_pitch = port_present_frame(&bad_pitch, &pal, false, NULL);
    if (rc_bad_pitch != PORT_FRAME_ERR_INVALID_PITCH) {
        port_present_shutdown();
        snprintf(out_buf, out_cap, "PRESENT_ERR: bad pitch rc=%d\n", rc_bad_pitch);
        return -6;
    }

    // 5. CPU16 fallback when T8 is disabled/forced off
    PortFrameStats st_cpu16;
    if (port_present_frame(&f1, &pal, true, &st_cpu16) != PORT_FRAME_OK ||
        st_cpu16.active_mode != PORT_PRESENT_MODE_CPU16_FALLBACK) {
        port_present_shutdown();
        snprintf(out_buf, out_cap, "PRESENT_ERR: CPU16 fallback failed\n");
        return -7;
    }

    // 6. 640x480 multi-strip check (strips == 2)
    static uint8_t hires_fb[480 * 640];
    memset(hires_fb, 1, sizeof(hires_fb));
    PortIndexedFrame f_hi = {hires_fb, 640, 480, 640, 3u, pal.generation};
    PortFrameStats st_hi;
    if (port_present_frame(&f_hi, &pal, false, &st_hi) != PORT_FRAME_OK || st_hi.strips_drawn != 2u) {
        port_present_shutdown();
        snprintf(out_buf, out_cap, "PRESENT_ERR: 640x480 strips=%u\n", (unsigned)st_hi.strips_drawn);
        return -8;
    }

    port_present_shutdown();

    int written = snprintf(
        out_buf, out_cap,
        "PRES_VP: dst=(%d,%d,%dx%d) strips=%u\n"
        "PRES_CRCS: idx=0x%08x p1=0x%08x p2=0x%08x p3=0x%08x cpu16=0x%08x\n"
        "PRES_GUARDS: bad_pitch=%d hi_strips=%u\n",
        st1.viewport.dst_x, st1.viewport.dst_y, st1.viewport.dst_w, st1.viewport.dst_h,
        (unsigned)st1.strips_drawn, (unsigned)st1.indexed_crc32, (unsigned)st1.presented_crc32,
        (unsigned)st2.presented_crc32, (unsigned)st3.presented_crc32,
        (unsigned)st_cpu16.presented_crc32, rc_bad_pitch, (unsigned)st_hi.strips_drawn);
    if (written < 0 || (size_t)written >= out_cap) {
        return -9;
    }
    return 0;
}

#ifdef SHOCKOLATE_PRESENT_HOST_MAIN
int main(void) {
    char buf[512];
    int rc = port_present_run_self_test(buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "PRESENT_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sPRESENT_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
