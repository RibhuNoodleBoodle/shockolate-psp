#include "port/psp/ge.h"

#include <stdio.h>
#include <string.h>

#ifdef __PSP__
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspkernel.h>
#endif

typedef struct GeVertex2DColor {
    uint32_t color;
    int16_t x;
    int16_t y;
    int16_t z;
} GeVertex2DColor;

static int compute_vram_layout(PortGe *ge) {
    // 512x272x4 = 557,056 bytes per 32-bit color buffer; 512x272x2 = 278,528 bytes for 16-bit depth.
    const size_t color_bytes = (size_t)PORT_GE_BUF_STRIDE * (size_t)PORT_GE_SCREEN_H * 4u;
    const size_t depth_bytes = (size_t)PORT_GE_BUF_STRIDE * (size_t)PORT_GE_SCREEN_H * 2u;

    ge->draw_vram_offset = 0u;
    ge->disp_vram_offset = color_bytes;
    ge->depth_vram_offset = color_bytes * 2u;
    ge->total_vram_bytes = color_bytes * 2u + depth_bytes;

    if (ge->total_vram_bytes > PORT_GE_VRAM_SIZE) {
        return PORT_GE_ERR_VRAM_OVERFLOW;
    }
    return PORT_GE_OK;
}

#ifdef __PSP__
static void configure_gu_pipeline(const PortGe *ge) {
    sceGuDrawBuffer(GU_PSM_8888, (void *)ge->draw_vram_offset, PORT_GE_BUF_STRIDE);
    sceGuDispBuffer(PORT_GE_SCREEN_W, PORT_GE_SCREEN_H, (void *)ge->disp_vram_offset, PORT_GE_BUF_STRIDE);
    sceGuDepthBuffer((void *)ge->depth_vram_offset, PORT_GE_BUF_STRIDE);

    sceGuOffset(2048u - (PORT_GE_SCREEN_W / 2u), 2048u - (PORT_GE_SCREEN_H / 2u));
    sceGuViewport(2048, 2048, PORT_GE_SCREEN_W, PORT_GE_SCREEN_H);
    sceGuScissor(0, 0, PORT_GE_SCREEN_W, PORT_GE_SCREEN_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_BLEND);
}
#endif

int port_ge_init(PortGe *ge, const PortGeConfig *cfg) {
    if (ge == NULL || cfg == NULL || cfg->list_buf == NULL) {
        return PORT_GE_ERR_INVALID;
    }
    if (ge->initialized) {
        return PORT_GE_ERR_STATE;
    }
    if (((uintptr_t)cfg->list_buf & (PORT_GE_LIST_ALIGN - 1u)) != 0u) {
        return PORT_GE_ERR_ALIGNMENT;
    }
    if (cfg->list_bytes < PORT_GE_MIN_LIST_BYTES) {
        return PORT_GE_ERR_LIST_TOO_SMALL;
    }

    memset(ge, 0, sizeof(*ge));
    if (compute_vram_layout(ge) != PORT_GE_OK) {
        memset(ge, 0, sizeof(*ge));
        return PORT_GE_ERR_VRAM_OVERFLOW;
    }

    ge->list_buf = cfg->list_buf;
    ge->list_bytes = cfg->list_bytes;
    ge->wait_vblank = cfg->wait_vblank;

#ifdef __PSP__
    sceGuInit();
    sceGuStart(GU_DIRECT, ge->list_buf);
    configure_gu_pipeline(ge);
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    if (ge->wait_vblank) {
        sceDisplayWaitVblankStart();
    }
    sceGuDisplay(GU_TRUE);
#endif

    ge->initialized = true;
    return PORT_GE_OK;
}

int port_ge_begin(PortGe *ge, uint32_t clear_abgr) {
    if (ge == NULL || !ge->initialized) {
        return PORT_GE_ERR_STATE;
    }
    if (ge->suspended || ge->in_frame) {
        return PORT_GE_ERR_STATE;
    }

    ge->in_frame = true;
#ifdef __PSP__
    sceGuStart(GU_DIRECT, ge->list_buf);
    sceGuScissor(0, 0, PORT_GE_SCREEN_W, PORT_GE_SCREEN_H);
    sceGuClearColor(clear_abgr);
    sceGuClear(GU_COLOR_BUFFER_BIT);
#else
    (void)clear_abgr;
#endif
    return PORT_GE_OK;
}

int port_ge_draw_corner_markers(PortGe *ge, uint32_t tl_abgr, uint32_t tr_abgr,
                                uint32_t bl_abgr, uint32_t br_abgr) {
    if (ge == NULL || !ge->initialized || !ge->in_frame || ge->suspended) {
        return PORT_GE_ERR_STATE;
    }

#ifdef __PSP__
    // 4 sprites = 8 vertices (top-left + bottom-right per sprite)
    if (ge->last_list_used + 256u >= ge->list_bytes) {
        return PORT_GE_ERR_LIST_TOO_SMALL;
    }
    GeVertex2DColor *v = (GeVertex2DColor *)sceGuGetMemory(8 * sizeof(GeVertex2DColor));
    if (v == NULL) {
        return PORT_GE_ERR_LIST_TOO_SMALL;
    }
    const int16_t sz = 16;
    const uint32_t cols[4] = {tl_abgr, tr_abgr, bl_abgr, br_abgr};
    const int16_t xs[4] = {0, (int16_t)(PORT_GE_SCREEN_W - sz), 0, (int16_t)(PORT_GE_SCREEN_W - sz)};
    const int16_t ys[4] = {0, 0, (int16_t)(PORT_GE_SCREEN_H - sz), (int16_t)(PORT_GE_SCREEN_H - sz)};

    for (int i = 0; i < 4; i++) {
        v[i * 2 + 0].color = cols[i];
        v[i * 2 + 0].x = xs[i];
        v[i * 2 + 0].y = ys[i];
        v[i * 2 + 0].z = 0;

        v[i * 2 + 1].color = cols[i];
        v[i * 2 + 1].x = (int16_t)(xs[i] + sz);
        v[i * 2 + 1].y = (int16_t)(ys[i] + sz);
        v[i * 2 + 1].z = 0;
    }
    sceKernelDcacheWritebackRange(v, 8 * sizeof(GeVertex2DColor));
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 8, NULL, v);
#else
    (void)tl_abgr;
    (void)tr_abgr;
    (void)bl_abgr;
    (void)br_abgr;
#endif
    return PORT_GE_OK;
}

int port_ge_finish(PortGe *ge) {
    if (ge == NULL || !ge->initialized || !ge->in_frame) {
        return PORT_GE_ERR_STATE;
    }
#ifdef __PSP__
    int used = sceGuFinish();
    if (used < 0 || (size_t)used >= ge->list_bytes) {
        ge->in_frame = false;
        return PORT_GE_ERR_LIST_TOO_SMALL;
    }
    ge->last_list_used = (size_t)used;
    if ((size_t)used > ge->max_list_used) {
        ge->max_list_used = (size_t)used;
    }
#else
    ge->last_list_used = 128u;
    if (ge->last_list_used > ge->max_list_used) {
        ge->max_list_used = ge->last_list_used;
    }
#endif
    ge->in_frame = false;
    return PORT_GE_OK;
}

int port_ge_fence(PortGe *ge) {
    if (ge == NULL || !ge->initialized) {
        return PORT_GE_ERR_STATE;
    }
#ifdef __PSP__
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
#endif
    return PORT_GE_OK;
}

int port_ge_swap(PortGe *ge) {
    if (ge == NULL || !ge->initialized || ge->in_frame || ge->suspended) {
        return PORT_GE_ERR_STATE;
    }
#ifdef __PSP__
    if (ge->wait_vblank) {
        sceDisplayWaitVblankStart();
    }
    sceGuSwapBuffers();
#endif
    ge->active_buf ^= 1u;
    ge->frame_count++;
    return PORT_GE_OK;
}

int port_ge_suspend(PortGe *ge) {
    if (ge == NULL || !ge->initialized || ge->suspended) {
        return PORT_GE_ERR_STATE;
    }
#ifdef __PSP__
    if (ge->in_frame) {
        sceGuFinish();
        ge->in_frame = false;
    }
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    sceGuDisplay(GU_FALSE);
#else
    ge->in_frame = false;
#endif
    ge->suspended = true;
    return PORT_GE_OK;
}

int port_ge_resume(PortGe *ge) {
    if (ge == NULL || !ge->initialized || !ge->suspended) {
        return PORT_GE_ERR_STATE;
    }
#ifdef __PSP__
    sceGuStart(GU_DIRECT, ge->list_buf);
    configure_gu_pipeline(ge);
    sceGuFinish();
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    if (ge->wait_vblank) {
        sceDisplayWaitVblankStart();
    }
    sceGuDisplay(GU_TRUE);
#endif
    ge->suspended = false;
    ge->resume_count++;
    return PORT_GE_OK;
}

void port_ge_shutdown(PortGe *ge) {
    if (ge == NULL || !ge->initialized) {
        return;
    }
#ifdef __PSP__
    if (ge->in_frame) {
        sceGuFinish();
    }
    sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
    sceGuDisplay(GU_FALSE);
    sceGuTerm();
#endif
    memset(ge, 0, sizeof(*ge));
}

// --- Self-test: undersized/unaligned guard, 1000 alternating frames + suspend/resume, SDL nonvideo coexistence ---

#ifdef SHOCKOLATE_GE_SDL_COEXIST
#define SDL_MAIN_HANDLED
#include <SDL.h>
#endif

static uint8_t g_ge_list_storage[PORT_GE_DEFAULT_LIST_BYTES] __attribute__((aligned(64)));

int port_ge_run_self_test(char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap == 0) {
        return -1;
    }

    PortGe ge;
    memset(&ge, 0, sizeof(ge));

    // 1. Forced undersized list must fail safely
    PortGeConfig small_cfg = {g_ge_list_storage, 1024u, false};
    int rc_small = port_ge_init(&ge, &small_cfg);
    port_ge_shutdown(&ge); // safe no-op
    if (rc_small != PORT_GE_ERR_LIST_TOO_SMALL || ge.initialized) {
        snprintf(out_buf, out_cap, "GE_ERR: small list rc=%d\n", rc_small);
        return -2;
    }

    // 2. Forced unaligned list must fail safely
    PortGeConfig unaligned_cfg = {g_ge_list_storage + 4u, PORT_GE_MIN_LIST_BYTES, false};
    int rc_align = port_ge_init(&ge, &unaligned_cfg);
    if (rc_align != PORT_GE_ERR_ALIGNMENT || ge.initialized) {
        snprintf(out_buf, out_cap, "GE_ERR: unaligned list rc=%d\n", rc_align);
        return -3;
    }

    // 3. Initialize valid aligned list and render 1000 frames + mid-run suspend/resume
    PortGeConfig valid_cfg = {g_ge_list_storage, sizeof(g_ge_list_storage), false};
    int rc_init = port_ge_init(&ge, &valid_cfg);
    if (rc_init != PORT_GE_OK) {
        snprintf(out_buf, out_cap, "GE_ERR: init rc=%d\n", rc_init);
        return -4;
    }

    for (uint32_t f = 0; f < 1000u; f++) {
        if (f == 500u) {
            if (port_ge_suspend(&ge) != PORT_GE_OK || port_ge_resume(&ge) != PORT_GE_OK) {
                port_ge_shutdown(&ge);
                snprintf(out_buf, out_cap, "GE_ERR: suspend/resume failed at frame %u\n", (unsigned)f);
                return -5;
            }
        }
        uint32_t clear_col = ((f & 1u) == 0u) ? 0xFF201008u : 0xFF082010u;
        if (port_ge_begin(&ge, clear_col) != PORT_GE_OK ||
            port_ge_draw_corner_markers(&ge, 0xFF0000FFu, 0xFF00FF00u, 0xFFFF0000u, 0xFFFFFFFFu) != PORT_GE_OK ||
            port_ge_finish(&ge) != PORT_GE_OK ||
            port_ge_fence(&ge) != PORT_GE_OK ||
            port_ge_swap(&ge) != PORT_GE_OK) {
            port_ge_shutdown(&ge);
            snprintf(out_buf, out_cap, "GE_ERR: frame failed at %u\n", (unsigned)f);
            return -6;
        }
    }

    // 4. Non-video SDL coexistence check (verify SDL_INIT_VIDEO stays 0 while GE runs)
    int nonvideo_coexist_ok = 1;
#ifdef SHOCKOLATE_GE_SDL_COEXIST
    if (SDL_InitSubSystem(SDL_INIT_TIMER | SDL_INIT_AUDIO) != 0) {
        nonvideo_coexist_ok = 0;
    } else if (SDL_WasInit(SDL_INIT_VIDEO) != 0u) {
        nonvideo_coexist_ok = 0;
    }
#endif
    if (nonvideo_coexist_ok) {
        for (int k = 0; k < 10; k++) {
            if (port_ge_begin(&ge, 0xFF101010u) != PORT_GE_OK ||
                port_ge_draw_corner_markers(&ge, 0xFF00FFFFu, 0xFFFF00FFu, 0xFFFFFF00u, 0xFFFFFFFFu) != PORT_GE_OK ||
                port_ge_finish(&ge) != PORT_GE_OK ||
                port_ge_fence(&ge) != PORT_GE_OK ||
                port_ge_swap(&ge) != PORT_GE_OK) {
                nonvideo_coexist_ok = 0;
                break;
            }
        }
    }
#ifdef SHOCKOLATE_GE_SDL_COEXIST
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    SDL_QuitSubSystem(SDL_INIT_TIMER);
    SDL_Quit();
#endif

    uint32_t frames = ge.frame_count;
    uint32_t resumes = ge.resume_count;
    size_t vram_bytes = ge.total_vram_bytes;
    size_t max_list = ge.max_list_used;
    port_ge_shutdown(&ge);
    port_ge_shutdown(&ge); // idempotent teardown

    if (!nonvideo_coexist_ok || frames != 1010u || resumes != 1u || ge.initialized) {
        snprintf(out_buf, out_cap, "GE_ERR: frames=%u res=%u sdl=%d init=%d\n",
                 (unsigned)frames, (unsigned)resumes, nonvideo_coexist_ok, (int)ge.initialized);
        return -7;
    }

    int written = snprintf(out_buf, out_cap,
                           "GE_GUARDS: small=%d align=%d\n"
                           "GE_RUN: frames=%u resumes=%u vram=%zu max_list=%zu sdl_coexist=%d\n",
                           rc_small, rc_align, (unsigned)frames, (unsigned)resumes,
                           vram_bytes, max_list, nonvideo_coexist_ok);
    if (written < 0 || (size_t)written >= out_cap) {
        return -8;
    }
    return 0;
}

#ifdef SHOCKOLATE_GE_HOST_MAIN
int main(void) {
    char buf[512];
    int rc = port_ge_run_self_test(buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "GE_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sGE_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
