#include "port/simulation.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lg_types.h"
#include "lg.h"
#include "error.h"
#include "rect.h"
#include "2d.h"
#include "3d.h"
#include "res.h"
#include "edms.h"
#include "dirac.h"
#include "objects.h"
#include "objgame.h"
#include "objuse.h"
#include "doorparm.h"
#include "diffq.h"
#include "faketime.h"
#include "frflags.h"
#include "frprotox.h"
#include "map.h"
#include "player.h"
#include "pqueue.h"
#include "schedule.h"
#include "shodan.h"
#include "gamesys.h"
#include "gametime.h"
#include "lvldata.h"
#include "trigger.h"
#include "port/paths.h"
#include "port/psp/scene.h"
#include "port/world.h"

#define PORT_SIM_MAX_USHORT (0xFFFFu)
#define PORT_SIM_MAP_SCHEDULE_SIZE 64u
#define PORT_SIM_DOOR_SECRET_MASK 0xC0u
#define PORT_SIM_DOOR_SECRET_SHF 6u
#define PORT_SIM_AUTOCLOSE_TICKS 192u

// Owned by port/psp/scene.c in the linked PSP/host test image.
extern FullMap *global_fullmap;
extern Player player_struct;
extern Obj objs[NUM_OBJECTS];
extern volatile uint32_t *tmd_ticks;

// Owned by src/GameSrc/gametime.c.
extern ulong last_real_time;
extern char reflex_remainder;

// Simulation globals required by gametime.c and desktop-compatible gamesys loops.
LevelData level_gamedata;
Schedule game_seconds_schedule;
uchar time_passes = TRUE;
uchar game_paused = FALSE;
uchar gamesys_on = TRUE;
short fr_solidfr_time = 0;
short fr_sfx_time = 0;
short fr_surge_time = 0;

// Active simulation context for schedule_run() dispatch callbacks.
static PortSimContext *s_active_sim_ctx = NULL;
static ushort s_current_tstamp = 0;
static FullMap s_sim_fallback_fullmap;
static MapElem s_sim_fallback_map[MAP_COLS * MAP_ROWS];
static uint8_t s_door_autoclose_tst = (uint8_t)(PORT_SIM_AUTOCLOSE_TICKS >> 4);
static uint8_t s_trap_triggers_door = 1;
static int32_t s_active_trap_comparator = 0;

// M17 AI/collision bridge weak stubs for M16 standalone linking before EDMS is attached.
#if defined(__GNUC__)
#define PORT_SIM_WEAK __attribute__((weak))
#else
#define PORT_SIM_WEAK
#endif

PORT_SIM_WEAK void EDMS_control_Dirac_frame(physics_handle ph, fix forward, fix pitch, fix yaw,
                                            fix roll) {
    (void)ph;
    (void)forward;
    (void)pitch;
    (void)yaw;
    (void)roll;
}

PORT_SIM_WEAK void EDMS_control_pelvis(physics_handle ph, fix forward, fix turn, fix sidestep,
                                       fix lean, fix jump, int32_t crouch) {
    (void)ph;
    (void)forward;
    (void)turn;
    (void)sidestep;
    (void)lean;
    (void)jump;
    (void)crouch;
}

PORT_SIM_WEAK void EDMS_soliton_vector(fix timestep) { (void)timestep; }

static uint32_t sim_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static int sim_expand_tstamp(ushort s) {
    int gametime = (int)TICKS2TSTAMP(player_struct.game_time);
    int stamp = (int)s;
    if (stamp <= gametime - (int)(PORT_SIM_MAX_USHORT / 2u)) {
        stamp += (int)PORT_SIM_MAX_USHORT;
    } else if (stamp >= gametime + (int)(PORT_SIM_MAX_USHORT / 2u)) {
        stamp -= (int)PORT_SIM_MAX_USHORT;
    }
    return stamp;
}

static int sim_compare_tstamps(ushort t1, ushort t2) {
    return sim_expand_tstamp(t1) - sim_expand_tstamp(t2);
}

int compare_events(void *e1, void *e2) {
    const SchedEvent *ev1 = (const SchedEvent *)e1;
    const SchedEvent *ev2 = (const SchedEvent *)e2;
    return sim_compare_tstamps(ev1->timestamp, ev2->timestamp);
}

short qdata_get(short qdata) {
    short contents = (short)(qdata & 0xFFF);
    if (qdata & 0x1000) {
        if ((contents >= FIRST_SHODAN_QV) && (contents <= FIRST_SHODAN_QV + MAX_SHODOMETER_LEVEL)) {
            if (QUESTVAR_GET(MISSION_DIFF_QVAR) <= 1) {
                return 0;
            }
            short base_val = player_struct.initial_shodan_vals[contents - FIRST_SHODAN_QV];
            if (base_val <= 0) {
                return 255;
            }
            short retval = (short)((int32_t)QUESTVAR_GET(contents) * 255 / base_val);
            if (retval > 255) {
                retval = 255;
            }
            return retval;
        }
        return QUESTVAR_GET(contents);
    }
    if (qdata & 0x2000) {
        return QUESTBIT_GET(contents) ? 1 : 0;
    }
    return contents;
}

uchar comparator_check(int comparator, ObjID obj, uchar *special_code) {
    char shodo_qvar = (char)(FIRST_SHODAN_QV + player_struct.level);
    uchar fail_code = (uchar)(((uint32_t)comparator) >> 24);
    uint32_t masked = ((uint32_t)comparator) & 0xFFFFFFu;
    short fail_amt = 0;
    uchar truthval = FALSE;
    (void)obj;

    if (special_code != NULL) {
        *special_code = 0;
    }
    if (masked == 0u) {
        return TRUE;
    }

    short compval = (short)(masked >> 16);
    short cval;
    if (masked & 0x1000u) {
        cval = qdata_get((short)(0x1000u | (masked & 0xFFFu)));
    } else {
        cval = QUESTBIT_GET((uint16_t)(masked & 0xFFFu)) ? 1 : 0;
    }

    switch ((masked & 0xE000u) >> 13) {
    case 0:
        truthval = (cval == compval) ? TRUE : FALSE;
        fail_amt = (short)((cval >= compval) ? (cval - compval) : (compval - cval));
        break;
    case 1:
        truthval = (cval < compval) ? TRUE : FALSE;
        fail_amt = (short)(cval - compval);
        break;
    case 2:
        truthval = (cval <= compval) ? TRUE : FALSE;
        fail_amt = (short)(cval - compval);
        break;
    case 3:
        truthval = (cval > compval) ? TRUE : FALSE;
        fail_amt = (short)(compval - cval);
        break;
    case 4:
        truthval = (cval >= compval) ? TRUE : FALSE;
        fail_amt = (short)(compval - cval);
        break;
    case 5:
        truthval = (cval != compval) ? TRUE : FALSE;
        fail_amt = (short)((cval >= compval) ? (cval - compval) : (compval - cval));
        break;
    case 6:
        truthval = (compval > 128) ? TRUE : FALSE;
        break;
    default:
        truthval = FALSE;
        break;
    }

    if (!truthval && fail_code != 0 && special_code != NULL &&
        (int)(masked & 0xFFFu) == (int)shodo_qvar) {
        *special_code = (uchar)fail_amt;
    }
    return truthval;
}

static void sim_record_trace_event(PortSimContext *ctx, uint16_t event_type, ushort sched_ts,
                                   uint16_t object_id, uint16_t aux_id, uint8_t door_frame) {
    if (ctx == NULL) {
        return;
    }
    if (ctx->trace.count >= PORT_SIM_MAX_TRACE) {
        ctx->trace.dropped++;
        return;
    }
    PortSimTraceEvent *rec = &ctx->trace.events[ctx->trace.count];
    rec->seq = (uint16_t)ctx->trace.count;
    rec->event_type = event_type;
    rec->sched_timestamp = sched_ts;
    rec->object_id = object_id;
    rec->aux_id = aux_id;
    rec->game_tstamp = TICKS2TSTAMP(player_struct.game_time);
    rec->game_time = player_struct.game_time;
    rec->door_frame_after = door_frame;
    rec->quest_bit_val = QUESTBIT_GET(ctx->switch_questbit) ? 1u : 0u;
    rec->quest_var_val = QUESTVAR_GET(ctx->switch_questvar);
    ctx->trace.count++;
}

static void sim_trap_handler(Schedule *s, SchedEvent *ev) {
    const TrapSchedEvent *tev = (const TrapSchedEvent *)ev;
    ObjID target_id = tev->target_id;
    ObjID source_id = tev->source_id;
    uint8_t door_frame = 0;
    uchar special_code = 0;

    if (s_active_sim_ctx != NULL) {
        s_active_sim_ctx->comparator_evals++;
    }

    uchar passed = TRUE;
    if (s_active_trap_comparator != 0) {
        passed = comparator_check(s_active_trap_comparator, source_id, &special_code);
    }
    if (passed && s_active_sim_ctx != NULL) {
        s_active_sim_ctx->comparator_passes++;
    }

    if (passed && target_id > OBJ_NULL && target_id < NUM_OBJECTS &&
        objs[target_id].obclass == CLASS_DOOR) {
        if (s_trap_triggers_door) {
            if (DOOR_CLOSED(target_id)) {
                objs[target_id].info.current_frame = DOOR_OPEN_FRAME;
            } else {
                objs[target_id].info.current_frame = 0;
            }
            // Advance the top 2 bits of inst_flags like GameSrc door activation.
            uint8_t code = (uint8_t)(((objs[target_id].info.inst_flags >> PORT_SIM_DOOR_SECRET_SHF) + 1u) & 0x3u);
            objs[target_id].info.inst_flags = (ubyte)((objs[target_id].info.inst_flags & ~PORT_SIM_DOOR_SECRET_MASK) |
                                                      (code << PORT_SIM_DOOR_SECRET_SHF));

            if (s_active_sim_ctx != NULL) {
                QUESTVAR_SET(s_active_sim_ctx->switch_questvar,
                             (short)(QUESTVAR_GET(s_active_sim_ctx->switch_questvar) + 1));
            }

            // Schedule autoclose on the active map schedule when opened.
            if (!DOOR_CLOSED(target_id) && s_door_autoclose_tst > 0) {
                DoorSchedEvent dev;
                memset(&dev, 0, sizeof(dev));
                dev.timestamp = (ushort)(TICKS2TSTAMP(player_struct.game_time) + s_door_autoclose_tst);
                dev.type = DOOR_SCHED_EVENT;
                dev.door_id = target_id;
                dev.secret_code = code;
                schedule_event(s, (SchedEvent *)&dev);
            }
        }
        door_frame = objs[target_id].info.current_frame;
    }

    sim_record_trace_event(s_active_sim_ctx, TRAP_SCHED_EVENT, tev->timestamp,
                           (uint16_t)target_id, (uint16_t)source_id, door_frame);
}

static void sim_door_handler(Schedule *s, SchedEvent *ev) {
    (void)s;
    const DoorSchedEvent *dev = (const DoorSchedEvent *)ev;
    ObjID door_id = dev->door_id;
    uint8_t door_frame = 0;

    if (door_id > OBJ_NULL && door_id < NUM_OBJECTS && objs[door_id].obclass == CLASS_DOOR) {
        ushort curr_code = (ushort)(objs[door_id].info.inst_flags >> PORT_SIM_DOOR_SECRET_SHF);
        if (dev->secret_code == curr_code && !DOOR_REALLY_CLOSED(door_id)) {
            objs[door_id].info.current_frame = 0;
            if (s_active_sim_ctx != NULL) {
                QUESTVAR_SET(s_active_sim_ctx->switch_questvar,
                             (short)(QUESTVAR_GET(s_active_sim_ctx->switch_questvar) + 1));
            }
        }
        door_frame = objs[door_id].info.current_frame;
    }

    sim_record_trace_event(s_active_sim_ctx, DOOR_SCHED_EVENT, dev->timestamp,
                           (uint16_t)door_id, (uint16_t)dev->secret_code, door_frame);
}

errtype schedule_init(Schedule *s, int size, uchar grow) {
    if (s == NULL || size <= 0) {
        return ERR_RANGE;
    }
    return pqueue_init(&s->queue, size, (int)sizeof(SchedEvent), compare_events, grow);
}

errtype schedule_free(Schedule *s) {
    if (s == NULL) {
        return ERR_NULL;
    }
    if (s->queue.vec == NULL) {
        s->queue.size = 0;
        s->queue.fullness = 0;
        return OK;
    }
    errtype err = pqueue_destroy(&s->queue);
    s->queue.vec = NULL;
    s->queue.size = 0;
    s->queue.fullness = 0;
    return err;
}

errtype schedule_event(Schedule *s, SchedEvent *ev) {
    if (s == NULL || ev == NULL || s->queue.vec == NULL) {
        return ERR_NULL;
    }
    if (!time_passes) {
        return ERR_NOEFFECT;
    }
    if (s_current_tstamp > 0 && sim_compare_tstamps(ev->timestamp, s_current_tstamp) < 0) {
        return ERR_NOEFFECT;
    }
    return pqueue_insert(&s->queue, ev);
}

errtype schedule_reset(Schedule *s) {
    if (s == NULL) {
        return ERR_NULL;
    }
    s->queue.fullness = 0;
    return OK;
}

void reset_schedules(void) {
    if (global_fullmap != NULL) {
        for (int i = 0; i < NUM_MAP_SCHEDULES; i++) {
            schedule_reset(&global_fullmap->sched[i]);
        }
    }
    schedule_reset(&game_seconds_schedule);
}

errtype schedule_run(Schedule *s, ushort time) {
    SchedEvent ev;
    errtype err;
    if (s == NULL || s->queue.vec == NULL) {
        return ERR_NULL;
    }
    s_current_tstamp = time;
    for (err = pqueue_least(&s->queue, &ev); err == OK && sim_compare_tstamps(ev.timestamp, time) < 0;
         err = pqueue_least(&s->queue, &ev)) {
        // Extract before dispatch or after: match Shockolate schedule.c order (dispatch then extract).
        if (ev.type == DOOR_SCHED_EVENT) {
            sim_door_handler(s, &ev);
        } else if (ev.type == TRAP_SCHED_EVENT) {
            sim_trap_handler(s, &ev);
        } else {
            sim_record_trace_event(s_active_sim_ctx, ev.type, ev.timestamp, 0, 0, 0);
        }
        pqueue_extract(&s->queue, &ev);
    }
    s_current_tstamp = 0;
    return OK;
}

void run_schedules(void) {
    if (global_fullmap != NULL) {
        schedule_run(&global_fullmap->sched[MAP_SCHEDULE_GAMETIME],
                     TICKS2TSTAMP(player_struct.game_time));
    }
    schedule_run(&game_seconds_schedule, TICKS2TSTAMP(player_struct.game_time));
}

static void sim_gamesys_tick_effects(void) {
    if (!gamesys_on) {
        return;
    }
    if (fr_solidfr_time > 0) {
        fr_solidfr_time = (short)(fr_solidfr_time - player_struct.deltat);
        if (fr_solidfr_time <= 0) {
            fr_solidfr_time = 0;
            fr_global_mod_flag(0, (int)FR_SOLIDFR_MASK);
        }
    }
    if (fr_sfx_time > 0) {
        fr_sfx_time = (short)(fr_sfx_time - player_struct.deltat);
        if (fr_sfx_time <= 0) {
            fr_sfx_time = 0;
            fr_global_mod_flag(0, (int)FR_SFX_MASK);
        }
    }
    if (fr_surge_time > 0) {
        fr_surge_time = (short)(fr_surge_time - player_struct.deltat);
        if (fr_surge_time <= 0) {
            fr_surge_time = 0;
        }
    }
}

int port_sim_init(PortSimContext *ctx) {
    if (ctx == NULL) {
        return PORT_SIM_ERR_INVALID;
    }
    memset(ctx, 0, sizeof(*ctx));

    if (global_fullmap == NULL) {
        memset(&s_sim_fallback_fullmap, 0, sizeof(s_sim_fallback_fullmap));
        memset(s_sim_fallback_map, 0, sizeof(s_sim_fallback_map));
        s_sim_fallback_fullmap.x_size = MAP_COLS;
        s_sim_fallback_fullmap.y_size = MAP_ROWS;
        s_sim_fallback_fullmap.x_shft = DEFAULT_XSHF;
        s_sim_fallback_fullmap.y_shft = DEFAULT_YSHF;
        s_sim_fallback_fullmap.z_shft = 2;
        s_sim_fallback_fullmap.map = s_sim_fallback_map;
        global_fullmap = &s_sim_fallback_fullmap;
    }

    if (global_fullmap->sched[MAP_SCHEDULE_GAMETIME].queue.vec != NULL) {
        schedule_free(&global_fullmap->sched[MAP_SCHEDULE_GAMETIME]);
    }
    if (game_seconds_schedule.queue.vec != NULL) {
        schedule_free(&game_seconds_schedule);
    }

    if (schedule_init(&global_fullmap->sched[MAP_SCHEDULE_GAMETIME],
                      PORT_SIM_MAP_SCHEDULE_SIZE, TRUE) != OK) {
        return PORT_SIM_ERR_STATE;
    }
    ctx->map_sched_ready = true;

    if (schedule_init(&game_seconds_schedule, GAME_SCHEDULE_SIZE, FALSE) != OK) {
        schedule_free(&global_fullmap->sched[MAP_SCHEDULE_GAMETIME]);
        ctx->map_sched_ready = false;
        return PORT_SIM_ERR_STATE;
    }
    ctx->game_sched_ready = true;

    memset(&level_gamedata, 0, sizeof(level_gamedata));
    time_passes = TRUE;
    game_paused = FALSE;
    gamesys_on = TRUE;
    fr_solidfr_time = 0;
    fr_sfx_time = 0;
    fr_surge_time = 0;
    player_struct.deltat = 0;
    s_active_sim_ctx = ctx;
    ctx->initialized = true;
    return PORT_SIM_OK;
}

void port_sim_shutdown(PortSimContext *ctx) {
    if (global_fullmap != NULL && global_fullmap->sched[MAP_SCHEDULE_GAMETIME].queue.vec != NULL) {
        schedule_free(&global_fullmap->sched[MAP_SCHEDULE_GAMETIME]);
    }
    if (game_seconds_schedule.queue.vec != NULL) {
        schedule_free(&game_seconds_schedule);
    }
    if (s_active_sim_ctx == ctx) {
        s_active_sim_ctx = NULL;
    }
    if (ctx != NULL) {
        ctx->map_sched_ready = false;
        ctx->game_sched_ready = false;
        ctx->initialized = false;
    }
}

void port_sim_reset_clock(PortSimContext *ctx, uint32_t start_ticks, uint32_t start_game_time) {
    if (tmd_ticks != NULL) {
        *tmd_ticks = start_ticks;
    }
    player_struct.game_time = start_game_time;
    player_struct.deltat = 0;
    last_real_time = start_ticks;
    reflex_remainder = 0;
    s_current_tstamp = 0;
    if (ctx != NULL) {
        memset(&ctx->trace, 0, sizeof(ctx->trace));
        ctx->paused_ticks_skipped = 0;
        ctx->comparator_evals = 0;
        ctx->comparator_passes = 0;
    }
}

void port_sim_set_paused(bool paused) {
    if (paused && !game_paused) {
        game_paused = TRUE;
        suspend_game_time();
    } else if (!paused && game_paused) {
        game_paused = FALSE;
        resume_game_time();
    }
}

void port_sim_set_time_passes(bool enabled) {
    time_passes = enabled ? TRUE : FALSE;
}

int port_sim_step(PortSimContext *ctx, uint32_t next_ticks) {
    if (ctx == NULL || !ctx->initialized || tmd_ticks == NULL) {
        return PORT_SIM_ERR_INVALID;
    }
    s_active_sim_ctx = ctx;
    *tmd_ticks = next_ticks;

    // Preserve Shockolate src/GameSrc/gameloop.c:game_loop pause gating:
    // paused ticks do not advance update_state() or run gamesys_run().
    if (game_paused) {
        ctx->paused_ticks_skipped++;
        return PORT_SIM_ERR_PAUSED;
    }

    update_state(time_passes);
    if (time_passes) {
        sim_gamesys_tick_effects();
    } else {
        ctx->paused_ticks_skipped++;
    }
    return PORT_SIM_OK;
}

int port_sim_schedule_timed_switch(PortSimContext *ctx, uint32_t delay_ticks, int32_t comparator,
                                   uint16_t trap_id, uint16_t door_id, uint8_t autoclose_delay_tst) {
    if (ctx == NULL || !ctx->initialized || global_fullmap == NULL) {
        return PORT_SIM_ERR_INVALID;
    }
    if (game_paused || !time_passes) {
        return PORT_SIM_ERR_PAUSED;
    }
    if (door_id == 0 || door_id >= NUM_OBJECTS || objs[door_id].obclass != CLASS_DOOR) {
        return PORT_SIM_ERR_INVALID;
    }

    uchar special_code = 0;
    ctx->comparator_evals++;
    if (!comparator_check((int)comparator, (ObjID)trap_id, &special_code)) {
        return PORT_SIM_ERR_COMP;
    }
    ctx->comparator_passes++;

    ctx->trap_obj_id = trap_id;
    ctx->door_obj_id = door_id;
    s_active_trap_comparator = comparator;
    s_trap_triggers_door = 1;
    s_door_autoclose_tst = autoclose_delay_tst;

    TrapSchedEvent tev;
    memset(&tev, 0, sizeof(tev));
    tev.timestamp = TICKS2TSTAMP(player_struct.game_time + delay_ticks);
    tev.type = TRAP_SCHED_EVENT;
    tev.target_id = (ObjID)door_id;
    tev.source_id = (ObjID)trap_id;

    errtype err = schedule_event(&global_fullmap->sched[MAP_SCHEDULE_GAMETIME], (SchedEvent *)&tev);
    if (err != OK) {
        return (err == ERR_NOEFFECT) ? PORT_SIM_ERR_PAUSED : PORT_SIM_ERR_FULL;
    }
    return PORT_SIM_OK;
}

uint32_t port_sim_trace_crc32(const PortSimTraceLog *trace) {
    if (trace == NULL) {
        return 0;
    }
    uint32_t count = (trace->count > PORT_SIM_MAX_TRACE) ? PORT_SIM_MAX_TRACE : trace->count;
    return sim_crc32((const uint8_t *)trace->events, (size_t)count * sizeof(trace->events[0]));
}

static bool sim_find_level_door_and_switch(uint16_t *out_door, uint16_t *out_switch) {
    uint16_t door = 0;
    uint16_t sw = 0;
    for (uint16_t i = 1; i < NUM_OBJECTS; i++) {
        if (!objs[i].active) {
            continue;
        }
        if (door == 0 && objs[i].obclass == CLASS_DOOR) {
            door = i;
        } else if (sw == 0 && (objs[i].obclass == CLASS_TRAP || objs[i].obclass == CLASS_FIXTURE)) {
            sw = i;
        }
        if (door != 0 && sw != 0) {
            break;
        }
    }
    if (door == 0) {
        return false;
    }
    if (sw == 0) {
        sw = 2;
    }
    *out_door = door;
    *out_switch = sw;
    return true;
}

int port_sim_run_self_test(const char *read_root, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }

    // 1. Negative input validation
    if (port_sim_init(NULL) != PORT_SIM_ERR_INVALID ||
        port_sim_step(NULL, 0) != PORT_SIM_ERR_INVALID ||
        schedule_init(NULL, 16, FALSE) != ERR_RANGE ||
        schedule_event(NULL, NULL) != ERR_NULL) {
        snprintf(out_buf, out_cap, "SIM_ERR: negative contract check failed\n");
        return -2;
    }

    // 2. Load real Level 1 from ARCHIVE.DAT when present alongside read_root.
    PortWorld world;
    memset(&world, 0, sizeof(world));
    PortPaths paths;
    memset(&paths, 0, sizeof(paths));
    bool live_world = false;

    if (read_root != NULL && read_root[0] != '\0') {
        PortPathsConfig pcfg = {read_root, read_root, true};
        if (port_paths_init(&paths, &pcfg) == PORT_PATH_OK) {
            if (port_world_open(&world, &paths, "ARCHIVE.DAT") == PORT_WORLD_OK &&
                port_world_load_level(&world, 1) == PORT_WORLD_OK) {
                live_world = true;
            } else {
                port_world_close(&world);
                port_paths_shutdown(&paths);
            }
        }
    }

    if (!live_world) {
        memset(&s_sim_fallback_fullmap, 0, sizeof(s_sim_fallback_fullmap));
        memset(s_sim_fallback_map, 0, sizeof(s_sim_fallback_map));
        s_sim_fallback_fullmap.x_size = MAP_COLS;
        s_sim_fallback_fullmap.y_size = MAP_ROWS;
        s_sim_fallback_fullmap.x_shft = DEFAULT_XSHF;
        s_sim_fallback_fullmap.y_shft = DEFAULT_YSHF;
        s_sim_fallback_fullmap.z_shft = 2;
        s_sim_fallback_fullmap.map = s_sim_fallback_map;
        global_fullmap = &s_sim_fallback_fullmap;
        memset(objs, 0, sizeof(objs));
        objs[10].active = TRUE;
        objs[10].obclass = CLASS_DOOR;
        objs[11].active = TRUE;
        objs[11].obclass = CLASS_TRAP;
    }

    uint16_t door_id = 0;
    uint16_t trap_id = 0;
    if (!sim_find_level_door_and_switch(&door_id, &trap_id)) {
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths);
        }
        snprintf(out_buf, out_cap, "SIM_ERR: no active door found in world\n");
        return -3;
    }

    // Ensure target door begins cleanly closed so open + autoclose transitions are deterministic.
    objs[door_id].info.current_frame = 0;
    objs[door_id].info.inst_flags &= (ubyte)(~PORT_SIM_DOOR_SECRET_MASK);

    PortSimContext ctx;
    if (port_sim_init(&ctx) != PORT_SIM_OK) {
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths);
        }
        snprintf(out_buf, out_cap, "SIM_ERR: port_sim_init failed\n");
        return -4;
    }

    ctx.switch_questbit = 12u;
    ctx.switch_questvar = 32u;
    memset(player_struct.questbits, 0, sizeof(player_struct.questbits));
    memset(player_struct.questvars, 0, sizeof(player_struct.questvars));
    memset(player_struct.drug_status, 0, sizeof(player_struct.drug_status));

    // Comparator requires QUESTVAR[32] == 2 (bits 23..16=2, op 0 ==, bit 12 questvar=1, idx=32).
    // Note: indices 0x10..0x1D are reserved for SHODOMETER per-level security checks in qdata_get().
    int32_t switch_comp = (int32_t)((2u << 16) | (0u << 13) | 0x1000u | 32u);
    port_sim_reset_clock(&ctx, 1000u, 1000u);

    // 3. Quest gate check: comparator must reject switch while questvar != 2, pass when set.
    if (port_sim_schedule_timed_switch(&ctx, 160u, switch_comp, trap_id, door_id, 12u) != PORT_SIM_ERR_COMP) {
        port_sim_shutdown(&ctx);
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths);
        }
        snprintf(out_buf, out_cap, "SIM_ERR: comparator failed to block switch\n");
        return -5;
    }

    QUESTBIT_ON(ctx.switch_questbit);
    QUESTVAR_SET(ctx.switch_questvar, 2);

    if (port_sim_schedule_timed_switch(&ctx, 160u, switch_comp, trap_id, door_id, 12u) != PORT_SIM_OK) {
        port_sim_shutdown(&ctx);
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths);
        }
        snprintf(out_buf, out_cap, "SIM_ERR: timed switch schedule failed\n");
        return -6;
    }

    // 4. Advance before trigger time, pause cleanly, verify zero time progression or premature dispatch.
    fr_solidfr_time = 60;
    fr_sfx_time = 40;
    uint32_t clk = 1000u;
    for (int f = 0; f < 4; f++) {
        clk += 20u;
        port_sim_step(&ctx, clk);
    }
    uint32_t pre_pause_game_time = player_struct.game_time; // 1080
    uint32_t pre_pause_events = ctx.trace.count;           // 0

    // Pause for 10 ticks (+200 real ticks); also attempt illegal schedule_event while time_passes==FALSE.
    port_sim_set_paused(true);
    for (int p = 0; p < 10; p++) {
        clk += 20u;
        int prc = port_sim_step(&ctx, clk);
        if (prc != PORT_SIM_ERR_PAUSED) {
            port_sim_shutdown(&ctx);
            snprintf(out_buf, out_cap, "SIM_ERR: paused step returned %d\n", prc);
            return -7;
        }
    }
    port_sim_set_paused(false);

    port_sim_set_time_passes(false);
    SchedEvent blocked_ev;
    memset(&blocked_ev, 0, sizeof(blocked_ev));
    blocked_ev.timestamp = TICKS2TSTAMP(player_struct.game_time + 32u);
    blocked_ev.type = TRAP_SCHED_EVENT;
    errtype blocked_err = schedule_event(&global_fullmap->sched[MAP_SCHEDULE_GAMETIME], &blocked_ev);
    for (int tp = 0; tp < 3; tp++) {
        clk += 20u;
        port_sim_step(&ctx, clk);
    }
    port_sim_set_time_passes(true);

    bool pause_ok = (pre_pause_game_time == 1080u &&
                     pre_pause_events == 0u &&
                     player_struct.game_time == pre_pause_game_time &&
                     ctx.trace.count == 0u &&
                     fr_solidfr_time == 0 &&
                     fr_sfx_time == 0 &&
                     blocked_err == ERR_NOEFFECT);
    if (!pause_ok) {
        port_sim_shutdown(&ctx);
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths);
        }
        snprintf(out_buf, out_cap,
                 "SIM_ERR: pause gate failed gt=%u pre=%u ev=%u sf=%d blocked=%d\n",
                 (unsigned)player_struct.game_time, (unsigned)pre_pause_game_time,
                 (unsigned)ctx.trace.count, (int)fr_solidfr_time, (int)blocked_err);
        return -8;
    }

    // 5. Resume deterministic trace clock through trap dispatch (door open) and autoclose (door close).
    // Trap scheduled at TICKS2TSTAMP(1000+160)=0x48 (1152 ticks), autoclose at +12 tstamps (1344..1360).
    for (int f = 0; f < 20; f++) {
        clk += 20u;
        port_sim_step(&ctx, clk);
    }

    uint32_t door_seq_count = ctx.trace.count;
    bool seq_ok = (door_seq_count == 2u &&
                   ctx.trace.events[0].event_type == TRAP_SCHED_EVENT &&
                   ctx.trace.events[0].object_id == door_id &&
                   ctx.trace.events[0].door_frame_after == DOOR_OPEN_FRAME &&
                   ctx.trace.events[0].quest_var_val == 3 &&
                   ctx.trace.events[1].event_type == DOOR_SCHED_EVENT &&
                   ctx.trace.events[1].object_id == door_id &&
                   ctx.trace.events[1].door_frame_after == 0 &&
                   ctx.trace.events[1].quest_var_val == 4 &&
                   objs[door_id].info.current_frame == 0);
    if (!seq_ok) {
        port_sim_shutdown(&ctx);
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths);
        }
        snprintf(out_buf, out_cap,
                 "SIM_ERR: door sequence failed cnt=%u e0=(%u,f=%u,qv=%d) e1=(%u,f=%u,qv=%d)\n",
                 (unsigned)door_seq_count,
                 (unsigned)ctx.trace.events[0].event_type,
                 (unsigned)ctx.trace.events[0].door_frame_after,
                 (int)ctx.trace.events[0].quest_var_val,
                 (unsigned)ctx.trace.events[1].event_type,
                 (unsigned)ctx.trace.events[1].door_frame_after,
                 (int)ctx.trace.events[1].quest_var_val);
        return -9;
    }

    uint32_t seq_crc = port_sim_trace_crc32(&ctx.trace);
    PortSimTraceEvent door_e0 = ctx.trace.events[0];
    PortSimTraceEvent door_e1 = ctx.trace.events[1];
    short door_qv = QUESTVAR_GET(ctx.switch_questvar);
    uint32_t door_pause_skip = ctx.paused_ticks_skipped;

    // 6. Test 16-bit TICKS2TSTAMP wrap (0xFFFF -> 0x0000) across both schedules with zero duplicate events.
    uint32_t wrap_start = (0xFFF0u << 4);
    port_sim_reset_clock(&ctx, wrap_start, wrap_start);
    s_active_trap_comparator = 0;
    s_trap_triggers_door = 0;

    TrapSchedEvent ev_pre;
    memset(&ev_pre, 0, sizeof(ev_pre));
    ev_pre.timestamp = 0xFFF8u;
    ev_pre.type = TRAP_SCHED_EVENT;
    ev_pre.target_id = (ObjID)door_id;
    ev_pre.source_id = (ObjID)trap_id;

    DoorSchedEvent ev_post;
    memset(&ev_post, 0, sizeof(ev_post));
    ev_post.timestamp = 0x0006u;
    ev_post.type = DOOR_SCHED_EVENT;
    ev_post.door_id = (ObjID)door_id;
    ev_post.secret_code = (ushort)(objs[door_id].info.inst_flags >> PORT_SIM_DOOR_SECRET_SHF);

    if (compare_events(&ev_pre, &ev_post) >= 0) {
        port_sim_shutdown(&ctx);
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths);
        }
        snprintf(out_buf, out_cap, "SIM_ERR: wrap comparator ordering invalid\n");
        return -10;
    }

    if (schedule_event(&global_fullmap->sched[MAP_SCHEDULE_GAMETIME], (SchedEvent *)&ev_pre) != OK ||
        schedule_event(&game_seconds_schedule, (SchedEvent *)&ev_post) != OK) {
        port_sim_shutdown(&ctx);
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths);
        }
        snprintf(out_buf, out_cap, "SIM_ERR: wrap schedule_event failed\n");
        return -11;
    }

    clk = wrap_start;
    for (int w = 0; w < 16; w++) {
        clk += 32u; // +2 tstamps/frame: 0xFFF0 -> 0x10010 (wraps to 0x0010)
        port_sim_step(&ctx, clk);
    }

    uint32_t wrap_crc = port_sim_trace_crc32(&ctx.trace);
    bool wrap_ok = (ctx.trace.count == 2u &&
                    ctx.trace.events[0].event_type == TRAP_SCHED_EVENT &&
                    ctx.trace.events[0].sched_timestamp == 0xFFF8u &&
                    ctx.trace.events[0].game_tstamp == 0xFFFAu &&
                    ctx.trace.events[1].event_type == DOOR_SCHED_EVENT &&
                    ctx.trace.events[1].sched_timestamp == 0x0006u &&
                    ctx.trace.events[1].game_tstamp == 0x0008u &&
                    global_fullmap->sched[MAP_SCHEDULE_GAMETIME].queue.fullness == 0 &&
                    game_seconds_schedule.queue.fullness == 0);

    port_sim_shutdown(&ctx);
    if (live_world) {
        port_world_close(&world);
        port_paths_shutdown(&paths);
    }

    if (!wrap_ok || global_fullmap->sched[MAP_SCHEDULE_GAMETIME].queue.vec != NULL ||
        game_seconds_schedule.queue.vec != NULL) {
        snprintf(out_buf, out_cap,
                 "SIM_ERR: wrap failed cnt=%u e0=(%u,0x%04x@0x%04x) e1=(%u,0x%04x@0x%04x)\n",
                 (unsigned)ctx.trace.count,
                 (unsigned)ctx.trace.events[0].event_type,
                 (unsigned)ctx.trace.events[0].sched_timestamp,
                 (unsigned)ctx.trace.events[0].game_tstamp,
                 (unsigned)ctx.trace.events[1].event_type,
                 (unsigned)ctx.trace.events[1].sched_timestamp,
                 (unsigned)ctx.trace.events[1].game_tstamp);
        return -12;
    }

    int written = snprintf(
        out_buf, out_cap,
        "SIM_WORLD: %s\n"
        "SIM_DOOR_SEQ: door=%u trap=%u qv=%d ev=%u e0=(%u,ts=0x%04x,gt=%u,f=%u) "
        "e1=(%u,ts=0x%04x,gt=%u,f=%u) pause_skip=%u crc=0x%08x\n"
        "SIM_WRAP: ev=%u pre=(0x%04x@0x%04x) post=(0x%04x@0x%04x) crc=0x%08x\n",
        live_world ? "LIVE_L1" : "SYNTHETIC",
        (unsigned)door_id, (unsigned)trap_id, (int)door_qv,
        (unsigned)door_seq_count,
        (unsigned)door_e0.event_type, (unsigned)door_e0.sched_timestamp,
        (unsigned)door_e0.game_time, (unsigned)door_e0.door_frame_after,
        (unsigned)door_e1.event_type, (unsigned)door_e1.sched_timestamp,
        (unsigned)door_e1.game_time, (unsigned)door_e1.door_frame_after,
        (unsigned)door_pause_skip, (unsigned)seq_crc,
        (unsigned)ctx.trace.count,
        (unsigned)ctx.trace.events[0].sched_timestamp, (unsigned)ctx.trace.events[0].game_tstamp,
        (unsigned)ctx.trace.events[1].sched_timestamp, (unsigned)ctx.trace.events[1].game_tstamp,
        (unsigned)wrap_crc);
    if (written < 0 || (size_t)written >= out_cap) {
        return -13;
    }
    return 0;
}

#ifdef SHOCKOLATE_SIM_HOST_MAIN
int main(int argc, char **argv) {
    const char *rroot = (argc > 1) ? argv[1] : "game/SSHOCK";
    char buf[1024];
    int rc = port_sim_run_self_test(rroot, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "SIM_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sSIM_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
