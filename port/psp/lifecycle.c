#include "port/platform.h"

#include <stdio.h>
#include <string.h>

#ifdef __PSP__
#include <pspkernel.h>
#include <psppower.h>

static PortPlatform *g_psp_cb_owner = NULL;

static int psp_exit_cb(int arg1, int arg2, void *common) {
    (void)arg1;
    (void)arg2;
    (void)common;
    if (g_psp_cb_owner != NULL) {
        port_platform_signal_callback(g_psp_cb_owner, PORT_CB_EXIT);
    }
    return 0;
}

static int psp_power_cb(int unknown, int power_info, void *common) {
    (void)unknown;
    (void)common;
    if (g_psp_cb_owner == NULL) {
        return 0;
    }
    if ((power_info & PSP_POWER_CB_SUSPENDING) != 0) {
        port_platform_signal_callback(g_psp_cb_owner, PORT_CB_SUSPEND);
    }
    if ((power_info & (PSP_POWER_CB_RESUMING | PSP_POWER_CB_RESUME_COMPLETE)) != 0) {
        port_platform_signal_callback(g_psp_cb_owner, PORT_CB_RESUME);
    }
    if ((power_info & PSP_POWER_CB_BATTERY_LOW) != 0) {
        port_platform_signal_callback(g_psp_cb_owner, PORT_CB_BATTERY_LOW);
    }
    return 0;
}

static int psp_callback_thread(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    int exit_cbid = sceKernelCreateCallback("ShockExitCB", psp_exit_cb, NULL);
    if (exit_cbid >= 0) {
        sceKernelRegisterExitCallback(exit_cbid);
    }
    int pwr_cbid = sceKernelCreateCallback("ShockPowerCB", psp_power_cb, NULL);
    if (pwr_cbid >= 0) {
        scePowerRegisterCallback(-1, pwr_cbid);
    }
    sceKernelSleepThreadCB();
    return 0;
}
#endif

uint64_t port_platform_default_clock_ms(void *ctx) {
    (void)ctx;
#ifdef __PSP__
    SceInt64 us = sceKernelGetSystemTimeWide();
    return (us > 0) ? (uint64_t)us / 1000ULL : 0ULL;
#else
    return 0ULL;
#endif
}

static void shutdown_active_stages_reverse(PortPlatform *plat) {
    while (plat->active_stages > 0) {
        size_t idx = plat->active_stages - 1;
        plat->active_stages--;
        if (plat->stages[idx].shutdown != NULL) {
            plat->stages[idx].shutdown(plat->stages[idx].ctx);
        }
    }
}

int port_platform_start(PortPlatform *plat, const PortPlatformConfig *cfg) {
    if (plat == NULL || cfg == NULL) {
        return -1;
    }
    if (plat->initialized) {
        return -2;
    }
    if (cfg->stage_count > PORT_MAX_STAGES) {
        return -3;
    }
    if (cfg->stage_count > 0 && cfg->stages == NULL) {
        return -4;
    }

    memset(plat, 0, sizeof(*plat));
    plat->stage_count = cfg->stage_count;
    for (size_t i = 0; i < cfg->stage_count; i++) {
        plat->stages[i] = cfg->stages[i];
    }
    plat->clock_fn = (cfg->clock_fn != NULL) ? cfg->clock_fn : port_platform_default_clock_ms;
    plat->clock_ctx = cfg->clock_ctx;
    plat->max_frame_delta_ms =
        (cfg->max_frame_delta_ms > 0) ? cfg->max_frame_delta_ms : PORT_DEFAULT_MAX_DELTA_MS;

    uint64_t now = plat->clock_fn(plat->clock_ctx);
    plat->base_raw_ms = now;
    plat->last_raw_ms = now;
    plat->sim_ms = 0;
    plat->paused_sim_ms = 0;
    plat->absorbed_ms = 0;

    for (size_t i = 0; i < plat->stage_count; i++) {
        if (plat->stages[i].init != NULL) {
            int rc = plat->stages[i].init(plat->stages[i].ctx);
            if (rc != 0) {
                shutdown_active_stages_reverse(plat);
                memset(plat, 0, sizeof(*plat));
                return rc;
            }
        }
        plat->active_stages = i + 1;
    }

    plat->exit_cb_thid = -1;
#ifdef __PSP__
    if (cfg->register_psp_callbacks) {
        g_psp_cb_owner = plat;
        int thid = sceKernelCreateThread("shock_cb_thread", psp_callback_thread, 0x11, 0xFA0, 0, NULL);
        if (thid < 0) {
            g_psp_cb_owner = NULL;
            shutdown_active_stages_reverse(plat);
            memset(plat, 0, sizeof(*plat));
            return thid;
        }
        int start_rc = sceKernelStartThread(thid, 0, NULL);
        if (start_rc < 0) {
            sceKernelDeleteThread(thid);
            g_psp_cb_owner = NULL;
            shutdown_active_stages_reverse(plat);
            memset(plat, 0, sizeof(*plat));
            return start_rc;
        }
        plat->exit_cb_thid = thid;
        plat->psp_callbacks_registered = true;
    }
#endif

    plat->initialized = true;
    return 0;
}

uint64_t port_platform_now_ms(PortPlatform *plat) {
    if (plat == NULL || !plat->initialized) {
        return 0ULL;
    }
    if (plat->suspended) {
        return plat->paused_sim_ms;
    }
    uint64_t raw = plat->clock_fn(plat->clock_ctx);
    if (raw < plat->last_raw_ms) {
        // Monotonic guard: absorb backwards jumps without negative delta.
        plat->last_raw_ms = raw;
        return plat->sim_ms;
    }
    uint64_t delta = raw - plat->last_raw_ms;
    plat->last_raw_ms = raw;
    if (plat->max_frame_delta_ms > 0 && delta > (uint64_t)plat->max_frame_delta_ms) {
        plat->absorbed_ms += delta - (uint64_t)plat->max_frame_delta_ms;
        delta = (uint64_t)plat->max_frame_delta_ms;
    }
    plat->sim_ms += delta;
    return plat->sim_ms;
}

uint32_t port_platform_tick_count(PortPlatform *plat) {
    return port_ticks_from_ms(port_platform_now_ms(plat));
}

void port_platform_signal_callback(PortPlatform *plat, uint32_t flags) {
    if (plat == NULL) {
        return;
    }
    if ((flags & PORT_CB_EXIT) != 0) {
        plat->exit_requested = true;
    }
    plat->pending_cb_flags |= flags;
}

uint32_t port_platform_poll_callbacks(PortPlatform *plat) {
    if (plat == NULL || !plat->initialized) {
        return 0;
    }
    uint32_t flags = plat->pending_cb_flags;
    plat->pending_cb_flags = 0;

    if ((flags & PORT_CB_EXIT) != 0) {
        plat->exit_requested = true;
    }
    if ((flags & PORT_CB_SUSPEND) != 0) {
        port_platform_suspend(plat);
    }
    if ((flags & PORT_CB_RESUME) != 0) {
        port_platform_resume(plat);
    }
    return flags;
}

void port_platform_suspend(PortPlatform *plat) {
    if (plat == NULL || !plat->initialized || plat->suspended) {
        return;
    }
    plat->paused_sim_ms = port_platform_now_ms(plat);
    plat->suspended = true;

    for (size_t i = plat->active_stages; i > 0; i--) {
        size_t idx = i - 1;
        if (plat->stages[idx].suspend != NULL) {
            plat->stages[idx].suspend(plat->stages[idx].ctx);
        }
    }
}

void port_platform_resume(PortPlatform *plat) {
    if (plat == NULL || !plat->initialized || !plat->suspended) {
        return;
    }
    uint64_t raw = plat->clock_fn(plat->clock_ctx);
    if (raw > plat->last_raw_ms) {
        plat->absorbed_ms += (raw - plat->last_raw_ms);
    }
    plat->last_raw_ms = raw;
    plat->sim_ms = plat->paused_sim_ms;
    plat->suspended = false;

    for (size_t i = 0; i < plat->active_stages; i++) {
        if (plat->stages[i].resume != NULL) {
            plat->stages[i].resume(plat->stages[i].ctx);
        }
    }
}

void port_platform_stop(PortPlatform *plat) {
    if (plat == NULL || !plat->initialized) {
        return;
    }
    shutdown_active_stages_reverse(plat);
#ifdef __PSP__
    if (plat->psp_callbacks_registered && g_psp_cb_owner == plat) {
        g_psp_cb_owner = NULL;
    }
#endif
    plat->initialized = false;
    plat->suspended = false;
}

bool port_platform_should_exit(const PortPlatform *plat) {
    return (plat != NULL) ? plat->exit_requested : false;
}

// --- Controlled self-test (shared by host oracle and PSP EBOOT) ---

typedef struct TestStageLog {
    char seq[64];
    size_t len;
    int fail_index;
} TestStageLog;

typedef struct TestStageCtx {
    TestStageLog *log;
    int id;
} TestStageCtx;

static uint64_t g_mock_raw_ms = 0;

static uint64_t mock_clock_fn(void *ctx) {
    (void)ctx;
    return g_mock_raw_ms;
}

static void log_op(TestStageLog *log, char kind, int id) {
    if (log->len + 4 < sizeof(log->seq)) {
        log->seq[log->len++] = kind;
        log->seq[log->len++] = (char)('0' + id);
        log->seq[log->len] = '\0';
    }
}

static int test_stage_init(void *ctx) {
    TestStageCtx *c = (TestStageCtx *)ctx;
    log_op(c->log, 'I', c->id);
    if (c->log->fail_index == c->id) {
        return -10 - c->id;
    }
    return 0;
}

static void test_stage_suspend(void *ctx) {
    TestStageCtx *c = (TestStageCtx *)ctx;
    log_op(c->log, 'P', c->id);
}

static void test_stage_resume(void *ctx) {
    TestStageCtx *c = (TestStageCtx *)ctx;
    log_op(c->log, 'R', c->id);
}

static void test_stage_shutdown(void *ctx) {
    TestStageCtx *c = (TestStageCtx *)ctx;
    log_op(c->log, 'S', c->id);
}

int port_platform_run_self_test(char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap == 0) {
        return -1;
    }

    // 1. Wide 100/357 conversion checks including 32-bit ms*100 overflow boundary
    const uint32_t t_357 = port_ticks_from_ms(357ULL);
    const uint32_t t_wrap_before = port_ticks_from_ms(42949672ULL); // 42,949,672 * 100 = 4,294,967,200 < 2^32
    const uint32_t t_wrap_after = port_ticks_from_ms(42949673ULL);  // overflows 32-bit ms*100, wide must stay exact
    const uint32_t t_u32_max = port_ticks_from_ms(0xFFFFFFFFULL);
    if (t_357 != 100u || t_wrap_before != 12030720u || t_wrap_after != 12030720u || t_u32_max != 1203072071u) {
        snprintf(out_buf, out_cap, "LIFECYCLE_ERR: tick conversion mismatch (%u,%u,%u,%u)\n",
                 (unsigned)t_357, (unsigned)t_wrap_before, (unsigned)t_wrap_after, (unsigned)t_u32_max);
        return -2;
    }

    // 2. Failed start at stage 2 must unwind [1, 0] in reverse order and ignore subsequent stop
    TestStageLog fail_log;
    memset(&fail_log, 0, sizeof(fail_log));
    fail_log.fail_index = 2;
    TestStageCtx fctx[3] = {{&fail_log, 0}, {&fail_log, 1}, {&fail_log, 2}};
    PortStageOps fstages[3] = {
        {"s0", test_stage_init, test_stage_suspend, test_stage_resume, test_stage_shutdown, &fctx[0]},
        {"s1", test_stage_init, test_stage_suspend, test_stage_resume, test_stage_shutdown, &fctx[1]},
        {"s2", test_stage_init, test_stage_suspend, test_stage_resume, test_stage_shutdown, &fctx[2]},
    };
    PortPlatform plat;
    memset(&plat, 0, sizeof(plat));
    g_mock_raw_ms = 1000ULL;
    PortPlatformConfig fcfg = {fstages, 3, mock_clock_fn, NULL, 100u, false};
    int fail_rc = port_platform_start(&plat, &fcfg);
    port_platform_stop(&plat);
    if (fail_rc == 0 || strcmp(fail_log.seq, "I0I1I2S1S0") != 0 || plat.initialized) {
        snprintf(out_buf, out_cap, "LIFECYCLE_ERR: failed-start unwind=%s rc=%d\n", fail_log.seq, fail_rc);
        return -3;
    }

    // 3. Normal lifecycle: start, advance, suspend (idempotent), sleep 60s, resume (idempotent),
    //    long stall clamp (5000ms -> 100ms), exit cb flag, and double stop (no double cleanup).
    TestStageLog ok_log;
    memset(&ok_log, 0, sizeof(ok_log));
    ok_log.fail_index = -1;
    TestStageCtx octx[3] = {{&ok_log, 0}, {&ok_log, 1}, {&ok_log, 2}};
    PortStageOps ostages[3] = {
        {"s0", test_stage_init, test_stage_suspend, test_stage_resume, test_stage_shutdown, &octx[0]},
        {"s1", test_stage_init, test_stage_suspend, test_stage_resume, test_stage_shutdown, &octx[1]},
        {"s2", test_stage_init, test_stage_suspend, test_stage_resume, test_stage_shutdown, &octx[2]},
    };
    g_mock_raw_ms = 5000ULL;
    PortPlatformConfig ocfg = {ostages, 3, mock_clock_fn, NULL, 100u, false};
    if (port_platform_start(&plat, &ocfg) != 0) {
        snprintf(out_buf, out_cap, "LIFECYCLE_ERR: normal start failed\n");
        return -4;
    }
    g_mock_raw_ms += 50ULL;
    uint64_t ms_pre = port_platform_now_ms(&plat);

    port_platform_signal_callback(&plat, PORT_CB_SUSPEND);
    port_platform_poll_callbacks(&plat);
    port_platform_suspend(&plat); // duplicate suspend must be ignored
    g_mock_raw_ms += 60000ULL;    // 60s sleep while suspended
    uint64_t ms_during_suspend = port_platform_now_ms(&plat);

    port_platform_signal_callback(&plat, PORT_CB_RESUME);
    port_platform_poll_callbacks(&plat);
    port_platform_resume(&plat); // duplicate resume must be ignored
    uint64_t ms_after_resume = port_platform_now_ms(&plat);

    // Long stall of 5000ms must clamp to 100ms
    g_mock_raw_ms += 5000ULL;
    uint64_t ms_after_stall = port_platform_now_ms(&plat);
    uint32_t ticks_final = port_platform_tick_count(&plat);

    port_platform_signal_callback(&plat, PORT_CB_EXIT);
    port_platform_poll_callbacks(&plat);
    bool exit_flag = port_platform_should_exit(&plat);

    port_platform_stop(&plat);
    port_platform_stop(&plat); // duplicate stop must not double-shutdown

    if (ms_pre != 50ULL || ms_during_suspend != 50ULL || ms_after_resume != 50ULL ||
        ms_after_stall != 150ULL || !exit_flag ||
        strcmp(ok_log.seq, "I0I1I2P2P1P0R0R1R2S2S1S0") != 0) {
        snprintf(out_buf, out_cap,
                 "LIFECYCLE_ERR: seq=%s pre=%llu susp=%llu res=%llu stall=%llu exit=%d\n",
                 ok_log.seq, (unsigned long long)ms_pre, (unsigned long long)ms_during_suspend,
                 (unsigned long long)ms_after_resume, (unsigned long long)ms_after_stall, (int)exit_flag);
        return -5;
    }

    int written = snprintf(out_buf, out_cap,
                           "CLOCK_CONV: t357=%u twrap=%u tu32max=%u\n"
                           "LIFECYCLE_FAIL_UNWIND: %s\n"
                           "LIFECYCLE_SEQ: %s\n"
                           "LIFECYCLE_MS: pre=%llu susp=%llu res=%llu stall=%llu ticks=%u absorbed=%llu\n",
                           (unsigned)t_357, (unsigned)t_wrap_after, (unsigned)t_u32_max, fail_log.seq,
                           ok_log.seq, (unsigned long long)ms_pre, (unsigned long long)ms_during_suspend,
                           (unsigned long long)ms_after_resume, (unsigned long long)ms_after_stall,
                           (unsigned)ticks_final, (unsigned long long)plat.absorbed_ms);
    if (written < 0 || (size_t)written >= out_cap) {
        return -6;
    }
    return 0;
}

#ifdef SHOCKOLATE_LIFECYCLE_HOST_MAIN
int main(void) {
    char buf[512];
    int rc = port_platform_run_self_test(buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "LIFECYCLE_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sLIFECYCLE_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
