#ifndef SHOCKOLATE_PORT_PLATFORM_H
#define SHOCKOLATE_PORT_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_MAX_STAGES 16
#define PORT_DEFAULT_MAX_DELTA_MS 100u

enum {
    PORT_CB_EXIT = 1u << 0,
    PORT_CB_SUSPEND = 1u << 1,
    PORT_CB_RESUME = 1u << 2,
    PORT_CB_BATTERY_LOW = 1u << 3
};

typedef uint64_t (*PortClockSourceFn)(void *ctx);

typedef struct PortStageOps {
    const char *name;
    int (*init)(void *ctx);
    void (*suspend)(void *ctx);
    void (*resume)(void *ctx);
    void (*shutdown)(void *ctx);
    void *ctx;
} PortStageOps;

typedef struct PortPlatformConfig {
    const PortStageOps *stages;
    size_t stage_count;
    PortClockSourceFn clock_fn;
    void *clock_ctx;
    uint32_t max_frame_delta_ms;
    bool register_psp_callbacks;
} PortPlatformConfig;

typedef struct PortPlatform {
    bool initialized;
    bool suspended;
    bool exit_requested;
    bool psp_callbacks_registered;
    size_t stage_count;
    size_t active_stages;
    PortStageOps stages[PORT_MAX_STAGES];
    PortClockSourceFn clock_fn;
    void *clock_ctx;
    uint32_t max_frame_delta_ms;
    uint64_t base_raw_ms;
    uint64_t last_raw_ms;
    uint64_t paused_sim_ms;
    uint64_t sim_ms;
    uint64_t absorbed_ms;
    volatile uint32_t pending_cb_flags;
    int exit_cb_thid;
} PortPlatform;

static inline uint32_t port_ticks_from_ms(uint64_t ms) {
    return (uint32_t)((ms * 100ULL) / 357ULL);
}

int port_platform_start(PortPlatform *plat, const PortPlatformConfig *cfg);
uint64_t port_platform_now_ms(PortPlatform *plat);
uint32_t port_platform_tick_count(PortPlatform *plat);
void port_platform_signal_callback(PortPlatform *plat, uint32_t flags);
uint32_t port_platform_poll_callbacks(PortPlatform *plat);
void port_platform_suspend(PortPlatform *plat);
void port_platform_resume(PortPlatform *plat);
void port_platform_stop(PortPlatform *plat);
bool port_platform_should_exit(const PortPlatform *plat);
uint64_t port_platform_default_clock_ms(void *ctx);

int port_platform_run_self_test(char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_PLATFORM_H
