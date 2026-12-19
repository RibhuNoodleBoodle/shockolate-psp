#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "2d.h"
#include "lg.h"
#include "port/frame.h"
#include "port/psp/canvas.h"
#include "port/psp/ge.h"
#include "port/psp/scene.h"

#ifdef __PSP__
#include <pspkernel.h>
#else
#include <sys/time.h>
#endif

#define PORT_GM_OK 0
#define PORT_GM_ERR_INVALID -1
#define PORT_GM_ERR_STATE -2
#define PORT_GM_ERR_INCOMPLETE -3
#define PORT_GM_ERR_SIGN_OFF_BLOCKED -4

#define PORT_GM_BUDGET_30HZ_US 33333u
#define PORT_GM_BUDGET_60HZ_US 16667u
#define PORT_GM_DRAW_BOUND_US 4000u
#define PORT_GM_DRAW_BOUND_STATES 64u

typedef enum PortGeProfileVerdict {
    PORT_GM_VERDICT_KEEP_INDEXED = 0,
    PORT_GM_VERDICT_BATCH_EXPERIMENT = 1
} PortGeProfileVerdict;

typedef struct PortGeTrace {
    uint32_t frames;
    uint64_t world_total_us;
    uint64_t hud_total_us;
    uint64_t t8_present_total_us;
    uint64_t cpu16_present_total_us;

    uint32_t world_state_transitions;
    uint32_t hud_state_transitions;
    uint32_t present_state_transitions;

    uint32_t t8_upload_bytes_per_frame;
    uint32_t cpu16_upload_bytes_per_frame;
    uint32_t clut_upload_bytes;
    uint32_t strips_per_frame;

    uint32_t t8_crc32;
    uint32_t cpu16_crc32;
    bool has_world;
    bool has_hud;
    bool has_t8_present;
    bool has_cpu16_fallback;
} PortGeTrace;

typedef struct PortGeEvaluation {
    uint32_t world_us_per_frame;
    uint32_t hud_us_per_frame;
    uint32_t t8_pres_us_per_frame;
    uint32_t cpu16_pres_us_per_frame;
    uint32_t total_t8_us_per_frame;
    bool fits_30hz;
    bool fits_60hz;
    bool draw_bound;
    bool new_renderer_work_required;
    bool perf_signoff_blocked;
    PortGeProfileVerdict verdict;
} PortGeEvaluation;

static uint64_t gm_now_us(void) {
#ifdef __PSP__
    return (uint64_t)sceKernelGetSystemTimeWide();
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000000ULL + (uint64_t)tv.tv_usec;
#endif
}

static uint32_t gm_pow2(uint32_t v) {
    uint32_t p = 1u;
    while (p < v && p < 512u) {
        p <<= 1u;
    }
    return p;
}

static int gm_validate_and_evaluate(const PortGeTrace *tr, PortGeEvaluation *out_ev) {
    if (tr == NULL || out_ev == NULL) {
        return PORT_GM_ERR_INVALID;
    }
    // Reject incomplete traces to block premature renderer optimization decisions.
    if (tr->frames == 0u || !tr->has_world || !tr->has_hud || !tr->has_t8_present ||
        !tr->has_cpu16_fallback || tr->t8_upload_bytes_per_frame == 0u ||
        tr->cpu16_upload_bytes_per_frame == 0u || tr->strips_per_frame == 0u ||
        tr->present_state_transitions == 0u || tr->t8_crc32 == 0u ||
        tr->t8_crc32 != tr->cpu16_crc32) {
        return PORT_GM_ERR_INCOMPLETE;
    }

    memset(out_ev, 0, sizeof(*out_ev));
    out_ev->world_us_per_frame = (uint32_t)(tr->world_total_us / tr->frames);
    out_ev->hud_us_per_frame = (uint32_t)(tr->hud_total_us / tr->frames);
    out_ev->t8_pres_us_per_frame = (uint32_t)(tr->t8_present_total_us / tr->frames);
    out_ev->cpu16_pres_us_per_frame = (uint32_t)(tr->cpu16_present_total_us / tr->frames);
    out_ev->total_t8_us_per_frame =
        out_ev->world_us_per_frame + out_ev->hud_us_per_frame + out_ev->t8_pres_us_per_frame;

    out_ev->fits_30hz = (out_ev->total_t8_us_per_frame <= PORT_GM_BUDGET_30HZ_US);
    out_ev->fits_60hz = (out_ev->total_t8_us_per_frame <= PORT_GM_BUDGET_60HZ_US);
    out_ev->draw_bound = (out_ev->t8_pres_us_per_frame > PORT_GM_DRAW_BOUND_US ||
                          tr->present_state_transitions > PORT_GM_DRAW_BOUND_STATES);
    out_ev->new_renderer_work_required = out_ev->draw_bound;
    out_ev->perf_signoff_blocked = out_ev->new_renderer_work_required;
    out_ev->verdict = out_ev->draw_bound ? PORT_GM_VERDICT_BATCH_EXPERIMENT
                                         : PORT_GM_VERDICT_KEEP_INDEXED;
    return PORT_GM_OK;
}

static void gm_render_hud_overlay(PortCanvas *cnv, grs_font *font, uint32_t frame_idx,
                                  uint32_t *out_states) {
    // Minimal 2D/HUD overlay state transitions: top status bar, MFD box, cursor, string
    port_canvas_draw_rect(cnv, 4, 4, 316, 18, 20);
    port_canvas_draw_rect(cnv, 8, 139, 82, 197, 24);
    port_canvas_draw_rect(cnv, 237, 139, 311, 197, 24);
    if (font != NULL) {
        char lbl[32];
        snprintf(lbl, sizeof(lbl), "HUD F%u", (unsigned)frame_idx);
        port_canvas_draw_text_bounded(cnv, font, lbl, 10, 7, 4, 4, 316, 18, 127);
    }
    port_canvas_draw_cursor(cnv, 160, 100, 127, 2);
    *out_states = 5u; // 3 rect fills + 1 font string + 1 cursor draw
}

int port_ge_metrics_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }

    // 1. Validate incomplete-trace rejection rules (anti-premature-optimization guard)
    PortGeTrace bad_tr;
    PortGeEvaluation eval;
    memset(&bad_tr, 0, sizeof(bad_tr));
    int rej0 = gm_validate_and_evaluate(NULL, &eval);
    int rej1 = gm_validate_and_evaluate(&bad_tr, &eval);

    bad_tr.frames = 10u;
    bad_tr.has_world = true;
    bad_tr.has_hud = false; // missing HUD benchmark
    bad_tr.has_t8_present = true;
    bad_tr.has_cpu16_fallback = true;
    bad_tr.t8_upload_bytes_per_frame = 131072u;
    bad_tr.cpu16_upload_bytes_per_frame = 262144u;
    bad_tr.strips_per_frame = 5u;
    bad_tr.present_state_transitions = 3u;
    bad_tr.t8_crc32 = 0x12345678u;
    bad_tr.cpu16_crc32 = 0x12345678u;
    int rej2 = gm_validate_and_evaluate(&bad_tr, &eval);

    bad_tr.has_hud = true;
    bad_tr.cpu16_crc32 = 0xDEADBEEFu; // fallback CRC mismatch
    int rej3 = gm_validate_and_evaluate(&bad_tr, &eval);

    // Also test draw-bound gate blocking dependent performance signoff if triggered
    PortGeTrace synth_db = bad_tr;
    synth_db.cpu16_crc32 = synth_db.t8_crc32;
    synth_db.t8_present_total_us = 60000ULL; // 6,000 us/frame (> 4,000 us draw-bound threshold)
    PortGeEvaluation eval_db;
    int db_rc = gm_validate_and_evaluate(&synth_db, &eval_db);
    bool draw_bound_blocks_ok =
        (db_rc == PORT_GM_OK && eval_db.draw_bound && eval_db.new_renderer_work_required &&
         eval_db.perf_signoff_blocked && eval_db.verdict == PORT_GM_VERDICT_BATCH_EXPERIMENT);

    if (rej0 != PORT_GM_ERR_INVALID || rej1 != PORT_GM_ERR_INCOMPLETE ||
        rej2 != PORT_GM_ERR_INCOMPLETE || rej3 != PORT_GM_ERR_INCOMPLETE || !draw_bound_blocks_ok) {
        snprintf(out_buf, out_cap, "GM_ERR: guard failed r0=%d r1=%d r2=%d r3=%d db=%d\n", rej0,
                 rej1, rej2, rej3, (int)draw_bound_blocks_ok);
        return -2;
    }

    // 2. Initialize PortCanvas + PortScene (dense 3D world) + PortPresent (T8 + CPU16 fallback)
    static uint8_t s_gm_pixels[320 * 200];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 320, s_gm_pixels, sizeof(s_gm_pixels)) != 0) {
        snprintf(out_buf, out_cap, "GM_ERR: canvas init failed\n");
        return -3;
    }
    if (port_present_init(present_on_ge) != PORT_FRAME_OK) {
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "GM_ERR: present init failed\n");
        return -4;
    }

    PortScene scene;
    if (port_scene_init(&scene, &cnv, 320, 200) != 0) {
        port_present_shutdown();
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "GM_ERR: scene init failed\n");
        return -5;
    }
    grs_font *font = port_canvas_create_synth_font();

    const uint32_t k_frames = 12u;
    PortGeTrace tr;
    memset(&tr, 0, sizeof(tr));
    tr.frames = k_frames;

    uint32_t tex_w = gm_pow2(320u); // 512
    uint32_t tex_h = gm_pow2(200u); // 256
    tr.t8_upload_bytes_per_frame = tex_w * tex_h * 1u;
    tr.cpu16_upload_bytes_per_frame = tex_w * tex_h * 2u;
    tr.clut_upload_bytes = PORT_FRAME_PALETTE_COLORS * 4u;

    uint32_t world_states = 0;
    uint32_t hud_states = 0;
    PortFrameStats fstats_t8;
    PortFrameStats fstats_cpu16;
    memset(&fstats_t8, 0, sizeof(fstats_t8));
    memset(&fstats_cpu16, 0, sizeof(fstats_cpu16));

    // Measure dense world separately from HUD and GE indexed present across k_frames
    for (uint32_t f = 0; f < k_frames; f++) {
        int yaw = (int)((f * 1024u) & 0xFFFFu);
        uint32_t wcrc = 0;

        uint64_t t0 = gm_now_us();
        if (port_scene_render_room(&scene, 0u, yaw, false, &wcrc) != 0) {
            if (font != NULL) {
                port_canvas_destroy_synth_font(font);
            }
            port_scene_shutdown(&scene);
            port_present_shutdown();
            port_canvas_shutdown(&cnv);
            snprintf(out_buf, out_cap, "GM_ERR: world render failed at frame %u\n", (unsigned)f);
            return -6;
        }
        uint64_t t1 = gm_now_us();
        tr.world_total_us += (t1 >= t0) ? (t1 - t0) : 0ULL;
        world_states = 1u + scene.tmaps_sampled; // palette bind + textured primitives

        uint64_t t2 = gm_now_us();
        gm_render_hud_overlay(&cnv, font, f, &hud_states);
        uint64_t t3 = gm_now_us();
        tr.hud_total_us += (t3 >= t2) ? (t3 - t2) : 0ULL;

        PortIndexedFrame pf;
        port_canvas_to_frame(&cnv, &pf);

        uint64_t t4 = gm_now_us();
        int prc = port_present_frame(&pf, &cnv.palette, false, &fstats_t8);
        uint64_t t5 = gm_now_us();
        if (prc != PORT_FRAME_OK || fstats_t8.active_mode != PORT_PRESENT_MODE_T8_CLUT) {
            if (font != NULL) {
                port_canvas_destroy_synth_font(font);
            }
            port_scene_shutdown(&scene);
            port_present_shutdown();
            port_canvas_shutdown(&cnv);
            snprintf(out_buf, out_cap, "GM_ERR: T8 present failed rc=%d mode=%d\n", prc,
                     (int)fstats_t8.active_mode);
            return -7;
        }
        tr.t8_present_total_us += (t5 >= t4) ? (t5 - t4) : 0ULL;

        // Also time retained working CPU16 (GU_PSM_5551) fallback
        uint64_t t6 = gm_now_us();
        int frc = port_present_frame(&pf, &cnv.palette, true, &fstats_cpu16);
        uint64_t t7 = gm_now_us();
        if (frc != PORT_FRAME_OK || fstats_cpu16.active_mode != PORT_PRESENT_MODE_CPU16_FALLBACK) {
            if (font != NULL) {
                port_canvas_destroy_synth_font(font);
            }
            port_scene_shutdown(&scene);
            port_present_shutdown();
            port_canvas_shutdown(&cnv);
            snprintf(out_buf, out_cap, "GM_ERR: CPU16 fallback failed rc=%d\n", frc);
            return -8;
        }
        tr.cpu16_present_total_us += (t7 >= t6) ? (t7 - t6) : 0ULL;
    }

    tr.has_world = true;
    tr.has_hud = true;
    tr.has_t8_present = true;
    tr.has_cpu16_fallback = true;
    tr.world_state_transitions = world_states;
    tr.hud_state_transitions = hud_states;
    // GE indexed present transitions: TexFunc/Mode + TexImage + CLUT load (first/dirty frame)
    tr.present_state_transitions = 3u;
    tr.strips_per_frame = fstats_t8.strips_drawn;
    tr.t8_crc32 = fstats_t8.indexed_crc32;
    tr.cpu16_crc32 = fstats_cpu16.indexed_crc32;

    if (font != NULL) {
        port_canvas_destroy_synth_font(font);
    }
    port_scene_shutdown(&scene);
    port_present_shutdown();
    port_canvas_shutdown(&cnv);

    int ev_rc = gm_validate_and_evaluate(&tr, &eval);
    if (ev_rc != PORT_GM_OK) {
        snprintf(out_buf, out_cap, "GM_ERR: final evaluation rejected rc=%d\n", ev_rc);
        return -9;
    }

    int w = snprintf(
        out_buf, out_cap,
        "GM_TIMING: frames=%u world_us=%u hud_us=%u t8_us=%u cpu16_us=%u total_us=%u "
        "b30=%d b60=%d\n"
        "GM_PROFILE: route=%s fallback=CPU16_OK t8_bytes=%u cpu16_bytes=%u clut=%u "
        "strips=%u st_hud=%u st_pres=%u rej=3 db_blk=%d crc=0x%08x\n",
        (unsigned)tr.frames, (unsigned)eval.world_us_per_frame, (unsigned)eval.hud_us_per_frame,
        (unsigned)eval.t8_pres_us_per_frame, (unsigned)eval.cpu16_pres_us_per_frame,
        (unsigned)eval.total_t8_us_per_frame, (int)eval.fits_30hz, (int)eval.fits_60hz,
        (eval.verdict == PORT_GM_VERDICT_KEEP_INDEXED) ? "INDEXED_T8_CLUT" : "BATCH_EXPERIMENT",
        (unsigned)tr.t8_upload_bytes_per_frame, (unsigned)tr.cpu16_upload_bytes_per_frame,
        (unsigned)tr.clut_upload_bytes, (unsigned)tr.strips_per_frame,
        (unsigned)tr.hud_state_transitions, (unsigned)tr.present_state_transitions,
        (int)eval.perf_signoff_blocked, (unsigned)tr.t8_crc32);
    if (w < 0 || (size_t)w >= out_cap) {
        return -10;
    }
    return 0;
}

#ifdef SHOCKOLATE_GE_METRICS_HOST_MAIN
int main(void) {
    char buf[1024];
    int rc = port_ge_metrics_run_self_test(true, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "GE_METRICS_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sGE_METRICS_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
