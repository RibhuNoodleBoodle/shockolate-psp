#include "port/actors.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-copy"
#endif
#include "fixpp.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

extern "C" {
#include "lg_types.h"
#include "lg.h"
#include "error.h"
#include "rect.h"
#include "2d.h"
#include "3d.h"
#include "res.h"
#include "lzw.h"
#include "fix.h"
#include "edms.h"
#include "dirac.h"
#include "map.h"
#include "tilename.h"
#include "objects.h"
#include "refstuf.h"
#include "objbit.h"
#include "objprop.h"
#include "objgame.h"
#include "objclass.h"
#include "doorparm.h"
#include "cybmem.h"
#include "faketime.h"
#include "player.h"
#include "frprotox.h"
#include "pathfind.h"
#include "tfdirect.h"
#include "port/paths.h"
#include "port/world.h"
#include "port/simulation.h"
}

// Owned by port/psp/scene.c.
extern "C" {
extern FullMap *global_fullmap;
extern Player player_struct;
extern Obj objs[NUM_OBJECTS];
extern ObjRef objRefs[NUM_REF_OBJECTS];
extern volatile uint32_t *tmd_ticks;
void fr_tfunc_grab_start(void);
void fr_tables_build(void);
void _fr_init_slopes(int zshf);
}

// Globals required by src/GameSrc/{pathfind.c, tfdirect.c, tfutil.c} and EDMS.
extern "C" {
uchar big_buffer[BIG_BUFFER_SIZE + 16384];
TerrainData terrain_info;
int ObjBaseArray[255];
ObjProp ObjProps[NUM_OBJECT];
ObjDoor objDoors[NUM_OBJECTS_DOOR];
}

// Dedicated EDMS solver workspace (avoids aliasing with pathfind_buffer in big_buffer).
static Q s_edms_workspace[MAX_OBJ][7][4];

typedef struct PortActorSlot {
    bool active;
    uint16_t obj_id;
    physics_handle ph;
    int32_t hp;
    int32_t radius_fix;
} PortActorSlot;

static PortActorSlot s_slots[PORT_ACTORS_MAX_SLOTS];
static uint32_t s_collision_count = 0;
static uint32_t s_door_collision_count = 0;
static bool s_actors_ready = false;

static uint32_t actors_fnv1a_step(uint32_t h, uint32_t v) {
    for (int b = 0; b < 4; b++) {
        h ^= (v >> (b * 8)) & 0xFFu;
        h *= 16777619u;
    }
    return h;
}

static uint32_t actors_crc32(const uint8_t *data, size_t len) {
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

extern "C" ObjID physics_handle_to_id(physics_handle p) {
    if (p < 0) {
        return OBJ_NULL;
    }
    for (int i = 0; i < PORT_ACTORS_MAX_SLOTS; i++) {
        if (s_slots[i].active && s_slots[i].ph == p) {
            return (ObjID)s_slots[i].obj_id;
        }
    }
    return OBJ_NULL;
}

extern "C" uchar special_terrain_hit(ObjID cobjid) {
    if (cobjid > OBJ_NULL && cobjid < NUM_OBJECTS && objs[cobjid].obclass == CLASS_DOOR) {
        s_door_collision_count++;
        return TRUE;
    }
    return FALSE;
}

extern "C" void tile_hit(int mx, int my) {
    (void)mx;
    (void)my;
}

static void actors_collision_callback(physics_handle caller, physics_handle victim, int32_t badness,
                                      int32_t data1, int32_t data2, fix location[3]) {
    (void)data1;
    (void)data2;
    (void)location;
    s_collision_count++;
    ObjID c_id = physics_handle_to_id(caller);
    ObjID v_id = physics_handle_to_id(victim);
    if ((c_id != OBJ_NULL && objs[c_id].obclass == CLASS_DOOR) ||
        (v_id != OBJ_NULL && objs[v_id].obclass == CLASS_DOOR)) {
        s_door_collision_count++;
    }
    if (badness > 800 && v_id != OBJ_NULL) {
        for (int i = 0; i < PORT_ACTORS_MAX_SLOTS; i++) {
            if (s_slots[i].active && s_slots[i].ph == victim && s_slots[i].hp > 0) {
                int32_t crush = (badness - 800) / 100;
                if (crush > 0) {
                    s_slots[i].hp = (s_slots[i].hp > crush) ? (s_slots[i].hp - crush) : 0;
                }
            }
        }
    }
}

static void actors_autodestruct_callback(physics_handle caller) { (void)caller; }
static void actors_awol_callback(physics_handle caller) { (void)caller; }
static void actors_sleeper_callback(physics_handle caller) { (void)caller; }

static PortActorSlot *actors_find_slot(uint16_t obj_id) {
    for (int i = 0; i < PORT_ACTORS_MAX_SLOTS; i++) {
        if (s_slots[i].active && s_slots[i].obj_id == obj_id) {
            return &s_slots[i];
        }
    }
    return NULL;
}

static uint32_t actors_compute_state_hash(uint32_t tick_idx) {
    uint32_t h = 2166136261u;
    h = actors_fnv1a_step(h, tick_idx);
    h = actors_fnv1a_step(h, s_collision_count);
    h = actors_fnv1a_step(h, s_door_collision_count);
    for (int i = 0; i < PORT_ACTORS_MAX_SLOTS; i++) {
        if (!s_slots[i].active) {
            continue;
        }
        State st;
        memset(&st, 0, sizeof(st));
        EDMS_get_state(s_slots[i].ph, &st);
        h = actors_fnv1a_step(h, s_slots[i].obj_id);
        h = actors_fnv1a_step(h, (uint32_t)st.X);
        h = actors_fnv1a_step(h, (uint32_t)st.Y);
        h = actors_fnv1a_step(h, (uint32_t)st.Z);
        h = actors_fnv1a_step(h, (uint32_t)st.alpha);
        h = actors_fnv1a_step(h, (uint32_t)s_slots[i].hp);
    }
    return h;
}

int port_actors_init(void) {
    port_actors_shutdown();

    memset(s_slots, 0, sizeof(s_slots));
    memset(s_edms_workspace, 0, sizeof(s_edms_workspace));
    memset(&terrain_info, 0, sizeof(terrain_info));
    memset(big_buffer, 0, sizeof(big_buffer));
    s_collision_count = 0;
    s_door_collision_count = 0;

    EDMS_data d;
    memset(&d, 0, sizeof(d));
    d.playfield_size = fix_make(MAP_XSIZE + 4, 0);
    d.min_physics_handle = 0;
    d.collision_callback = actors_collision_callback;
    d.snooz_callback = actors_sleeper_callback;
    d.autodestruct_callback = actors_autodestruct_callback;
    d.awol_callback = actors_awol_callback;
    d.argblock_pointer = (void *)s_edms_workspace;

    EDMS_startup(&d);
    if (EDMS_sanity_check() != 0) {
        return PORT_ACTORS_ERR_STATE;
    }

    fr_tables_build();
    if (global_fullmap != NULL) {
        _fr_init_slopes(global_fullmap->z_shft);
    }
    fr_tfunc_grab_start();
    reset_pathfinding();
    s_actors_ready = true;
    return PORT_ACTORS_OK;
}

void port_actors_shutdown(void) {
    for (int i = 0; i < PORT_ACTORS_MAX_SLOTS; i++) {
        if (s_slots[i].active) {
            EDMS_kill_object(s_slots[i].ph);
            if (s_slots[i].obj_id < NUM_OBJECTS) {
                objs[s_slots[i].obj_id].info.ph = -1;
            }
            s_slots[i].active = false;
        }
    }
    s_actors_ready = false;
}

int port_actors_spawn_robot(uint16_t obj_id, int32_t x_fix, int32_t y_fix, int32_t z_fix,
                            int32_t mass_fix, int32_t radius_fix, int32_t hp, bool antisocial) {
    if (!s_actors_ready || obj_id == OBJ_NULL || obj_id >= NUM_OBJECTS ||
        x_fix <= fix_make(1, 0) || y_fix <= fix_make(1, 0) ||
        x_fix >= fix_make(MAP_XSIZE - 1, 0) || y_fix >= fix_make(MAP_YSIZE - 1, 0) ||
        mass_fix <= 0 || radius_fix <= 0 || hp <= 0) {
        return PORT_ACTORS_ERR_INVALID;
    }
    if (actors_find_slot(obj_id) != NULL) {
        return PORT_ACTORS_ERR_INVALID;
    }

    int free_idx = -1;
    for (int i = 0; i < PORT_ACTORS_MAX_SLOTS; i++) {
        if (!s_slots[i].active) {
            free_idx = i;
            break;
        }
    }
    if (free_idx < 0) {
        return PORT_ACTORS_ERR_FULL;
    }

    Robot params;
    memset(&params, 0, sizeof(params));
    params.mass = (fix)mass_fix;
    params.size = (fix)radius_fix;
    params.hardness = fix_make(15, 0);
    params.pep = fix_make(5, 0);
    params.gravity = fix_make(4, 0);
    params.cyber_space = 0;

    State st;
    memset(&st, 0, sizeof(st));
    st.X = (fix)x_fix;
    st.Y = (fix)y_fix;
    st.Z = (fix)z_fix;

    physics_handle ph = EDMS_make_robot(&params, &st);
    if (ph < 0 || ph >= MAX_OBJ) {
        return PORT_ACTORS_ERR_FULL;
    }
    if (antisocial) {
        EDMS_make_robot_antisocial(ph);
    } else {
        EDMS_make_robot_social(ph);
    }
    // Tick once via soliton with dt=0.01s? Keep caller state intact during spawn, just register spatial hash via settle.
    EDMS_settle_object(ph);
    EDMS_soliton_vector(fix_make(0, 0x0400));

    s_slots[free_idx].active = true;
    s_slots[free_idx].obj_id = obj_id;
    s_slots[free_idx].ph = ph;
    s_slots[free_idx].hp = hp;
    s_slots[free_idx].radius_fix = radius_fix;

    objs[obj_id].info.ph = ph;
    return PORT_ACTORS_OK;
}

int port_actors_remove_actor(uint16_t obj_id) {
    PortActorSlot *slot = actors_find_slot(obj_id);
    if (slot == NULL) {
        return PORT_ACTORS_ERR_INVALID;
    }
    EDMS_kill_object(slot->ph);
    if (obj_id < NUM_OBJECTS) {
        objs[obj_id].info.ph = -1;
    }
    slot->active = false;
    return PORT_ACTORS_OK;
}

int port_actors_step_ai_and_physics(uint16_t obj_id, int32_t target_x_fix, int32_t target_y_fix,
                                    int32_t max_speed_fix, int32_t urgency_fix,
                                    uint32_t dt_ticks, int32_t *out_are_we_there,
                                    uint32_t *out_state_hash) {
    if (!s_actors_ready || dt_ticks == 0) {
        return PORT_ACTORS_ERR_INVALID;
    }
    PortActorSlot *slot = actors_find_slot(obj_id);
    if (slot == NULL) {
        return PORT_ACTORS_ERR_INVALID;
    }

    State st;
    memset(&st, 0, sizeof(st));
    EDMS_get_state(slot->ph, &st);

    fix dx = (fix)target_x_fix - st.X;
    fix dy = (fix)target_y_fix - st.Y;
    fix dist = fix_sqrt(fix_mul(dx, dx) + fix_mul(dy, dy));

    // Compute fixed heading (0..2*pi radians) toward target using Fixpoint::atan2 via FIXPP or fix_atan2.
    fixang ang = fix_atan2(dy, dx);
    // Convert fixang (0x10000 = 2*pi) to radians in fix (2*pi = 0x6487E).
    fix heading_rad = fix_mul((fix)ang, fix_make(6, 0x487E));
    fix are_we_there = 0;

    EDMS_ai_control_robot(slot->ph, heading_rad, (fix)max_speed_fix, 0, (fix)urgency_fix,
                          &are_we_there, dist);

    // Clamp solver timestep against CPU spikes: sub-step any delta exceeding 1/12s (CIT_CYCLE/12).
    const fix max_substep = fix_make(0, 0x1555); // ~0.0833 sec
    fix total_dt = fix_div(fix_make((int)dt_ticks, 0), fix_make(CIT_CYCLE, 0));
    while (total_dt > 0) {
        fix step = (total_dt > max_substep) ? max_substep : total_dt;
        EDMS_soliton_vector(step);
        total_dt -= step;
    }

    if (EDMS_sanity_check() != 0) {
        return PORT_ACTORS_ERR_STATE;
    }

    if (out_are_we_there != NULL) {
        *out_are_we_there = (int32_t)dist;
    }
    if (out_state_hash != NULL) {
        *out_state_hash = actors_compute_state_hash(dt_ticks);
    }
    return PORT_ACTORS_OK;
}

int port_actors_request_route(uint8_t sx, uint8_t sy, uint8_t dx, uint8_t dy,
                              uint8_t start_z, uint8_t dest_z, bool priority,
                              bool *out_found, uint8_t *out_steps) {
    if (global_fullmap == NULL || sx >= MAP_XSIZE || sy >= MAP_YSIZE ||
        dx >= MAP_XSIZE || dy >= MAP_YSIZE) {
        return PORT_ACTORS_ERR_INVALID;
    }
    LGPoint src = {(short)sx, (short)sy};
    LGPoint dst = {(short)dx, (short)dy};
    char pid = request_pathfind(src, dst, dest_z, start_z, priority ? TRUE : FALSE);
    if (pid < 0) {
        return PORT_ACTORS_ERR_INVALID;
    }
    check_requests(priority ? TRUE : FALSE);
    char nsteps = paths[(int)pid].num_steps;
    bool found = (nsteps > 0);
    if (out_found != NULL) {
        *out_found = found;
    }
    if (out_steps != NULL) {
        *out_steps = (uint8_t)(found ? nsteps : 0);
    }
    delete_path(pid);
    return PORT_ACTORS_OK;
}

int port_actors_fire_beam(int32_t ox_fix, int32_t oy_fix, int32_t oz_fix,
                          int32_t dx_fix, int32_t dy_fix, int32_t dz_fix,
                          int32_t range_fix, int32_t base_damage, uint16_t shooter_obj,
                          uint16_t *out_hit_obj, int32_t *out_hit_x_fix, int32_t *out_damage) {
    if (!s_actors_ready || range_fix <= 0 || base_damage < 0) {
        return PORT_ACTORS_ERR_INVALID;
    }
    fix origin[3] = {(fix)ox_fix, (fix)oy_fix, (fix)oz_fix};
    fix dir[3] = {(fix)dx_fix, (fix)dy_fix, (fix)dz_fix};

    physics_handle exclude_ph = -1;
    PortActorSlot *shooter = actors_find_slot(shooter_obj);
    if (shooter != NULL) {
        exclude_ph = shooter->ph;
    }

    physics_handle hit_ph = EDMS_beam_weapon(origin, dir, fix_make(1, 0), fix_make(1, 0),
                                             fix_make(0, 0x2000), (fix)range_fix,
                                             exclude_ph, exclude_ph);

    uint16_t hit_obj = OBJ_NULL;
    int32_t dmg = 0;
    if (hit_ph >= 0) {
        hit_obj = (uint16_t)physics_handle_to_id(hit_ph);
        PortActorSlot *victim = actors_find_slot(hit_obj);
        if (victim != NULL) {
            dmg = base_damage;
            victim->hp = (victim->hp > dmg) ? (victim->hp - dmg) : 0;
        }
    }

    if (out_hit_obj != NULL) {
        *out_hit_obj = hit_obj;
    }
    if (out_hit_x_fix != NULL) {
        *out_hit_x_fix = (int32_t)origin[0];
    }
    if (out_damage != NULL) {
        *out_damage = dmg;
    }
    return PORT_ACTORS_OK;
}

uint32_t port_actors_collision_count(void) { return s_collision_count; }

int port_actors_get_actor_state(uint16_t obj_id, int32_t *out_x_fix, int32_t *out_y_fix,
                                int32_t *out_z_fix, int32_t *out_hp) {
    PortActorSlot *slot = actors_find_slot(obj_id);
    if (slot == NULL) {
        return PORT_ACTORS_ERR_INVALID;
    }
    State st;
    memset(&st, 0, sizeof(st));
    EDMS_get_state(slot->ph, &st);
    if (out_x_fix != NULL) {
        *out_x_fix = (int32_t)st.X;
    }
    if (out_y_fix != NULL) {
        *out_y_fix = (int32_t)st.Y;
    }
    if (out_z_fix != NULL) {
        *out_z_fix = (int32_t)st.Z;
    }
    if (out_hp != NULL) {
        *out_hp = slot->hp;
    }
    return PORT_ACTORS_OK;
}

uint32_t port_actors_trace_crc32(const PortActorTrace *trace) {
    if (trace == NULL) {
        return 0;
    }
    uint32_t cnt = (trace->count > PORT_ACTORS_MAX_TRACE) ? PORT_ACTORS_MAX_TRACE : trace->count;
    return actors_crc32((const uint8_t *)trace->records, (size_t)cnt * sizeof(trace->records[0]));
}

static void actors_setup_test_corridor(void) {
    // Carve an isolated 7x5 corridor test chamber at tiles (2..8, 2..6).
    for (int y = 1; y <= 7; y++) {
        for (int x = 1; x <= 9; x++) {
            MapElem *m = MAP_GET_XY(x, y);
            memset(m, 0, sizeof(*m));
            if (x >= 2 && x <= 8 && y >= 2 && y <= 6) {
                me_tiletype_set(m, TILE_OPEN);
                me_height_flr_set(m, 0);
                me_height_ceil_set(m, 0); // 32 map units = 8.0 tiles ceiling
            } else {
                me_tiletype_set(m, TILE_SOLID);
            }
        }
    }
    fr_tables_build();
    if (global_fullmap != NULL) {
        _fr_init_slopes(global_fullmap->z_shft);
    }
    fr_tfunc_grab_start();
}

int port_actors_run_self_test(const char *read_root, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }

    // Touch Pelvis and Dirac frame paths softly so all EDMS model packages remain linked & exercised.
    if (port_actors_init() != PORT_ACTORS_OK) {
        snprintf(out_buf, out_cap, "ACTORS_ERR: port_actors_init failed\n");
        return -2;
    }

    if (port_actors_spawn_robot(OBJ_NULL, 0, 0, 0, 0, 0, 0, false) != PORT_ACTORS_ERR_INVALID ||
        port_actors_step_ai_and_physics(999, 0, 0, 0, 0, 0, NULL, NULL) != PORT_ACTORS_ERR_INVALID) {
        port_actors_shutdown();
        snprintf(out_buf, out_cap, "ACTORS_ERR: invalid input guards failed\n");
        return -3;
    }

    // Load live Citadel Level 1 from ARCHIVE.DAT when present.
    PortWorld world;
    memset(&world, 0, sizeof(world));
    PortPaths paths_ctx;
    memset(&paths_ctx, 0, sizeof(paths_ctx));
    bool live_world = false;

    if (read_root != NULL && read_root[0] != '\0') {
        PortPathsConfig pcfg = {read_root, read_root, true};
        if (port_paths_init(&paths_ctx, &pcfg) == PORT_PATH_OK) {
            if (port_world_open(&world, &paths_ctx, "ARCHIVE.DAT") == PORT_WORLD_OK &&
                port_world_load_level(&world, 1) == PORT_WORLD_OK) {
                live_world = true;
            } else {
                port_world_close(&world);
                port_paths_shutdown(&paths_ctx);
            }
        }
    }

    // Also run real Citadel Level 1 open-room pathfind before setting up bounded test corridor.
    bool live_route_ok = false;
    uint8_t live_route_steps = 0;
    if (live_world) {
        port_actors_request_route(32, 32, 32, 30, 0, 0, true, &live_route_ok, &live_route_steps);
    }

    // Configure clean bounded arena and ObjProps for deterministic AI/pathfind/door/beam tests.
    static FullMap s_fallback_fullmap;
    static MapElem s_fallback_tiles[MAP_COLS * MAP_ROWS];
    if (!live_world) {
        memset(&s_fallback_fullmap, 0, sizeof(s_fallback_fullmap));
        memset(s_fallback_tiles, 0, sizeof(s_fallback_tiles));
        s_fallback_fullmap.x_size = MAP_COLS;
        s_fallback_fullmap.y_size = MAP_ROWS;
        s_fallback_fullmap.x_shft = DEFAULT_XSHF;
        s_fallback_fullmap.y_shft = DEFAULT_YSHF;
        s_fallback_fullmap.z_shft = 2;
        s_fallback_fullmap.map = s_fallback_tiles;
        global_fullmap = &s_fallback_fullmap;
        memset(objs, 0, sizeof(objs));
        memset(objRefs, 0, sizeof(objRefs));
    }

    memset(ObjBaseArray, 0, sizeof(ObjBaseArray));
    memset(ObjProps, 0, sizeof(ObjProps));
    memset(objDoors, 0, sizeof(objDoors));
    memset(player_struct.questbits, 0, sizeof(player_struct.questbits));

    actors_setup_test_corridor();
    fr_compile_restart(global_fullmap);

    // 1. Pathfinding blocked route vs unlocked door route check (using real pathfind.c).
    const uint16_t kDoorObj = 40;
    const uint16_t kDoorRef = 40;
    ObjBaseArray[(CLASS_DOOR << 4) + 0] = 1;
    ObjProps[1].flags = TERRAIN_OBJECT;
    objs[kDoorObj].active = TRUE;
    objs[kDoorObj].obclass = CLASS_DOOR;
    objs[kDoorObj].subclass = 0;
    objs[kDoorObj].specID = 1;
    objs[kDoorObj].info.type = 0;
    objs[kDoorObj].info.current_frame = 0; // Closed door
    objs[kDoorObj].loc.x = (4 << 8) | 0x80;
    objs[kDoorObj].loc.y = (4 << 8) | 0x80;
    objs[kDoorObj].loc.h = 0x40; // blocks east-west boundary
    objDoors[1].locked = 5;
    QUESTBIT_ON(5);

    // Place a solid wall row separating x=4 except the doorway at (4,4), plus blocked door at (4,4).
    me_tiletype_set(MAP_GET_XY(4, 2), TILE_SOLID);
    me_tiletype_set(MAP_GET_XY(4, 3), TILE_SOLID);
    me_tiletype_set(MAP_GET_XY(4, 5), TILE_SOLID);
    me_tiletype_set(MAP_GET_XY(4, 6), TILE_SOLID);
    me_objref_set(MAP_GET_XY(4, 4), kDoorRef);
    objRefs[kDoorRef].obj = kDoorObj;
    objRefs[kDoorRef].next = OBJ_REF_NULL;

    bool blocked_found = true;
    uint8_t blocked_steps = 99;
    port_actors_request_route(3, 4, 6, 4, 0, 0, true, &blocked_found, &blocked_steps);

    // Unlock and open door -> route succeeds!
    QUESTBIT_OFF(5);
    objDoors[1].access_level = 0;
    objs[kDoorObj].info.current_frame = DOOR_OPEN_FRAME;
    bool open_found = false;
    uint8_t open_steps = 0;
    port_actors_request_route(3, 4, 6, 4, 0, 0, true, &open_found, &open_steps);

    if (blocked_found || blocked_steps != 0 || !open_found || open_steps == 0) {
        port_actors_shutdown();
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths_ctx);
        }
        snprintf(out_buf, out_cap, "ACTORS_ERR: pathfind door gate failed b=(%d,%u) o=(%d,%u)\n",
                 (int)blocked_found, (unsigned)blocked_steps, (int)open_found, (unsigned)open_steps);
        return -4;
    }

    // Clear the wall/door obstacle for free enemy waypoint travel test, keep clean 7x5 open chamber.
    me_objref_set(MAP_GET_XY(4, 4), OBJ_REF_NULL);
    actors_setup_test_corridor();
    fr_compile_restart(global_fullmap);

    // 2. Enemy robot waypoint convergence in normal game_loop tick order (Simulation -> AI -> EDMS).
    PortSimContext sim_ctx;
    if (port_sim_init(&sim_ctx) != PORT_SIM_OK) {
        port_actors_shutdown();
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths_ctx);
        }
        snprintf(out_buf, out_cap, "ACTORS_ERR: port_sim_init failed\n");
        return -5;
    }
    port_sim_reset_clock(&sim_ctx, 2000u, 2000u);

    const uint16_t kEnemyObj = 20;
    objs[kEnemyObj].active = TRUE;
    objs[kEnemyObj].obclass = CLASS_CRITTER;
    if (port_actors_spawn_robot(kEnemyObj, fix_make(2, 0x8000), fix_make(4, 0x8000),
                                fix_make(0, 0x8000), fix_make(1, 0), fix_make(0, 0x8000),
                                100, false) != PORT_ACTORS_OK) {
        port_sim_shutdown(&sim_ctx);
        port_actors_shutdown();
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths_ctx);
        }
        snprintf(out_buf, out_cap, "ACTORS_ERR: spawn enemy failed\n");
        return -6;
    }

    PortActorTrace trace;
    memset(&trace, 0, sizeof(trace));
    int32_t target_x = fix_make(6, 0x8000);
    int32_t target_y = fix_make(4, 0x8000);
    int32_t dist_to_wp = fix_make(10, 0);
    uint32_t sim_clk = 2000u;

    for (uint16_t t = 0; t < 56; t++) {
        sim_clk += 20u;
        port_sim_step(&sim_ctx, sim_clk);

        uint32_t shash = 0;
        if (port_actors_step_ai_and_physics(kEnemyObj, target_x, target_y,
                                            fix_make(2, 0), fix_make(0x30, 0),
                                            20u, &dist_to_wp, &shash) != PORT_ACTORS_OK) {
            port_sim_shutdown(&sim_ctx);
            port_actors_shutdown();
            if (live_world) {
                port_world_close(&world);
                port_paths_shutdown(&paths_ctx);
            }
            snprintf(out_buf, out_cap, "ACTORS_ERR: step failed at tick %u\n", (unsigned)t);
            return -7;
        }

        if (trace.count < PORT_ACTORS_MAX_TRACE) {
            PortActorTickRecord *rec = &trace.records[trace.count];
            rec->tick = t;
            rec->collision_events = (uint16_t)port_actors_collision_count();
            port_actors_get_actor_state(kEnemyObj, &rec->x_fix, &rec->y_fix, &rec->z_fix, &rec->hp);
            rec->state_hash = shash;
            trace.count++;
        }
    }

    int32_t wp_x = 0, wp_y = 0, wp_z = 0, wp_hp = 0;
    port_actors_get_actor_state(kEnemyObj, &wp_x, &wp_y, &wp_z, &wp_hp);
    uint32_t wp_trace_crc = port_actors_trace_crc32(&trace);

    if (dist_to_wp > fix_make(0, 0xA000)) {
        port_sim_shutdown(&sim_ctx);
        port_actors_shutdown();
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths_ctx);
        }
        snprintf(out_buf, out_cap, "ACTORS_ERR: enemy missed waypoint dist=0x%08x x=0x%08x\n",
                 (unsigned)dist_to_wp, (unsigned)wp_x);
        return -8;
    }

    // 3. Door collision test: spawn rigid closed-door physics bumper at (7.5, 4.5), drive robot into it.
    const uint16_t kDoorBumperObj = 21;
    objs[kDoorBumperObj].active = TRUE;
    objs[kDoorBumperObj].obclass = CLASS_DOOR;
    if (port_actors_spawn_robot(kDoorBumperObj, fix_make(7, 0x4000), fix_make(4, 0x8000),
                                fix_make(0, 0x5000), fix_make(80, 0), fix_make(0, 0x6000),
                                500, false) != PORT_ACTORS_OK) {
        port_sim_shutdown(&sim_ctx);
        port_actors_shutdown();
        snprintf(out_buf, out_cap, "ACTORS_ERR: spawn door bumper failed\n");
        return -9;
    }

    uint32_t pre_col = port_actors_collision_count();
    uint32_t pre_door_col = s_door_collision_count;
    for (int c = 0; c < 30; c++) {
        port_actors_step_ai_and_physics(kEnemyObj, fix_make(8, 0), fix_make(4, 0x8000),
                                        fix_make(3, 0), fix_make(0x30, 0), 20u, NULL, NULL);
    }
    int32_t post_door_x = 0, post_door_y = 0, post_door_z = 0, post_door_hp = 0;
    port_actors_get_actor_state(kEnemyObj, &post_door_x, &post_door_y, &post_door_z, &post_door_hp);
    uint32_t door_cols = s_door_collision_count - pre_door_col;
    uint32_t all_cols = port_actors_collision_count() - pre_col;

    if (door_cols == 0 || all_cols == 0 || post_door_x >= fix_make(7, 0x3000)) {
        port_sim_shutdown(&sim_ctx);
        port_actors_shutdown();
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&paths_ctx);
        }
        snprintf(out_buf, out_cap, "ACTORS_ERR: door collision failed cols=%u/%u x=0x%08x\n",
                 (unsigned)door_cols, (unsigned)all_cols, (unsigned)post_door_x);
        return -10;
    }
    port_actors_remove_actor(kDoorBumperObj);

    // 4. Projectile raycast & damage (unobstructed hit vs wall-blocked miss) + CPU spike clamp check.
    port_actors_remove_actor(kEnemyObj);
    const uint16_t kShooterObj = 22;
    objs[kShooterObj].active = TRUE;
    objs[kShooterObj].obclass = CLASS_CRITTER;
    if (port_actors_spawn_robot(kShooterObj, fix_make(2, 0x8000), fix_make(4, 0x8000),
                                fix_make(0, 0x8000), fix_make(1, 0), fix_make(0, 0x8000),
                                100, false) != PORT_ACTORS_OK ||
        port_actors_spawn_robot(kEnemyObj, fix_make(5, 0x8000), fix_make(4, 0x8000),
                                fix_make(0, 0x8000), fix_make(1, 0), fix_make(0, 0x8000),
                                100, false) != PORT_ACTORS_OK) {
        port_sim_shutdown(&sim_ctx);
        port_actors_shutdown();
        snprintf(out_buf, out_cap, "ACTORS_ERR: respawn beam target failed\n");
        return -11;
    }

    int32_t sx = 0, sy = 0, sz = 0, shp = 0;
    port_actors_get_actor_state(kEnemyObj, &sx, &sy, &sz, &shp);

    uint16_t hit1 = OBJ_NULL;
    int32_t hit1_x = 0, dmg1 = 0;
    port_actors_fire_beam(fix_make(2, 0x8000), fix_make(4, 0x8000), sz,
                          fix_make(1, 0), 0, 0, fix_make(6, 0), 25, kShooterObj,
                          &hit1, &hit1_x, &dmg1);

    // Place a solid pillar between shooter (2.5, 4.5) and enemy (5.5, 4.5) -> shot must miss.
    me_tiletype_set(MAP_GET_XY(4, 4), TILE_SOLID);
    fr_compile_restart(global_fullmap);
    fr_tfunc_grab_start();

    uint16_t hit2 = OBJ_NULL;
    int32_t hit2_x = 0, dmg2 = 0;
    port_actors_fire_beam(fix_make(2, 0x8000), fix_make(4, 0x8000), sz,
                          fix_make(1, 0), 0, 0, fix_make(6, 0), 25, kShooterObj,
                          &hit2, &hit2_x, &dmg2);

    int32_t final_x = 0, final_y = 0, final_z = 0, final_hp = 0;
    // Also exercise CPU spike step (dt=280 ticks = 1.0 sec) via bounded sub-steps.
    uint32_t spike_hash = 0;
    me_tiletype_set(MAP_GET_XY(4, 4), TILE_OPEN);
    fr_compile_restart(global_fullmap);
    fr_tfunc_grab_start();
    int spike_rc = port_actors_step_ai_and_physics(kEnemyObj, fix_make(6, 0x8000), fix_make(4, 0x8000),
                                                   fix_make(2, 0), fix_make(0x30, 0), 280u, NULL, &spike_hash);
    port_actors_get_actor_state(kEnemyObj, &final_x, &final_y, &final_z, &final_hp);

    port_sim_shutdown(&sim_ctx);
    port_actors_shutdown();
    if (live_world) {
        port_world_close(&world);
        port_paths_shutdown(&paths_ctx);
    }

    if (hit1 != kEnemyObj || dmg1 != 25 || hit2 != OBJ_NULL || dmg2 != 0 ||
        final_hp != 75 || spike_rc != PORT_ACTORS_OK) {
        snprintf(out_buf, out_cap,
                 "ACTORS_ERR: beam/spike failed h1=%u(%d) h2=%u(%d) hp=%d sp=%d\n",
                 (unsigned)hit1, (int)dmg1, (unsigned)hit2, (int)dmg2, (int)final_hp,
                 (int)spike_rc);
        return -12;
    }

    int written = snprintf(
        out_buf, out_cap,
        "ACTORS_WORLD: %s (l1_route=%d:%u blk=%u open=%u)\n"
        "ACTORS_WP: ticks=%u x=0x%08x y=0x%08x dist=0x%08x crc=0x%08x\n"
        "ACTORS_COL: door=%u all=%u stop_x=0x%08x\n"
        "ACTORS_BEAM: h1=%u(x=0x%08x,dmg=%d) h2=%u(dmg=%d) hp=%d spike=0x%08x\n",
        live_world ? "LIVE_L1" : "SYNTHETIC",
        (int)live_route_ok, (unsigned)live_route_steps,
        (unsigned)blocked_steps, (unsigned)open_steps,
        (unsigned)trace.count, (unsigned)wp_x, (unsigned)wp_y, (unsigned)dist_to_wp,
        (unsigned)wp_trace_crc,
        (unsigned)door_cols, (unsigned)all_cols, (unsigned)post_door_x,
        (unsigned)hit1, (unsigned)hit1_x, (int)dmg1,
        (unsigned)hit2, (int)dmg2, (int)final_hp, (unsigned)spike_hash);
    if (written < 0 || (size_t)written >= out_cap) {
        return -13;
    }
    return 0;
}

#ifdef SHOCKOLATE_ACTORS_HOST_MAIN
int main(int argc, char **argv) {
    const char *rroot = (argc > 1) ? argv[1] : "game/SSHOCK";
    char buf[1024];
    int rc = port_actors_run_self_test(rroot, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "ACTORS_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sACTORS_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
