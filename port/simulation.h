#ifndef SHOCKOLATE_PORT_SIMULATION_H
#define SHOCKOLATE_PORT_SIMULATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum PortSimStatus {
    PORT_SIM_OK = 0,
    PORT_SIM_ERR_INVALID = -1,
    PORT_SIM_ERR_PAUSED = -2,
    PORT_SIM_ERR_FULL = -3,
    PORT_SIM_ERR_COMP = -4,
    PORT_SIM_ERR_WORLD = -5,
    PORT_SIM_ERR_STATE = -6
} PortSimStatus;

#define PORT_SIM_MAX_TRACE 64

typedef struct PortSimTraceEvent {
    uint16_t seq;
    uint16_t event_type;
    uint16_t sched_timestamp;
    uint16_t object_id;
    uint16_t aux_id;
    uint16_t game_tstamp;
    uint32_t game_time;
    uint8_t door_frame_after;
    uint8_t quest_bit_val;
    int16_t quest_var_val;
} PortSimTraceEvent;

typedef struct PortSimTraceLog {
    uint32_t count;
    uint32_t dropped;
    PortSimTraceEvent events[PORT_SIM_MAX_TRACE];
} PortSimTraceLog;

typedef struct PortSimContext {
    bool initialized;
    bool map_sched_ready;
    bool game_sched_ready;
    uint16_t switch_questbit;
    uint16_t switch_questvar;
    uint16_t door_obj_id;
    uint16_t trap_obj_id;
    uint32_t paused_ticks_skipped;
    uint32_t comparator_evals;
    uint32_t comparator_passes;
    PortSimTraceLog trace;
} PortSimContext;

int port_sim_init(PortSimContext *ctx);
void port_sim_shutdown(PortSimContext *ctx);

void port_sim_reset_clock(PortSimContext *ctx, uint32_t start_ticks, uint32_t start_game_time);
void port_sim_set_paused(bool paused);
void port_sim_set_time_passes(bool enabled);

int port_sim_step(PortSimContext *ctx, uint32_t next_ticks);

int port_sim_schedule_timed_switch(PortSimContext *ctx, uint32_t delay_ticks, int32_t comparator,
                                   uint16_t trap_id, uint16_t door_id, uint8_t autoclose_delay_tst);

uint32_t port_sim_trace_crc32(const PortSimTraceLog *trace);

int port_sim_run_self_test(const char *read_root, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_SIMULATION_H
