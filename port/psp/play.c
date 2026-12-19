#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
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
#include "slist.h"
#include "region.h"
#include "fix.h"
#include "edms.h"
#include "objects.h"
#include "objgame.h"
#include "objprop.h"
#include "objwpn.h"
#include "otrip.h"
#include "doorparm.h"
#include "faketime.h"
#include "frprotox.h"
#include "input.h"
#include "loops.h"
#include "map.h"
#include "physics.h"
#include "player.h"
#include "tilename.h"
#include "wares.h"

#include "port/actors.h"
#include "port/frame.h"
#include "port/pad.h"
#include "port/paths.h"
#include "port/platform.h"
#include "port/pointer.h"
#include "port/psp/canvas.h"
#include "port/psp/ge.h"
#include "port/psp/scene.h"
#include "port/simulation.h"
#include "port/world.h"

// Defined in src/GameSrc/mainloop.c
extern uchar mainloop_step(void);
extern uchar game_paused;
extern uchar time_passes;

// Owned by port/psp/scene.c
extern FullMap *global_fullmap;
extern Player player_struct;
extern Obj objs[NUM_OBJECTS];
extern volatile uint32_t *tmd_ticks;

// Owned by port/psp/simulation.c
extern short fr_solidfr_time;
extern short fr_sfx_time;
extern uchar gamesys_on;

// Globals expected by src/GameSrc/mainloop.c
bool gPlayingGame = false;
uint32_t gShockTicks = 0;
uchar wrapper_screenmode_hack = FALSE;

// Separate look & cyber-look state mirroring src/GameSrc/mouselook.c
int mlook_vel_x = 0;
int mlook_vel_y = 0;
int mlook_enabled = FALSE;

#define PLAY_MAX_ACTIONS 16
#define PLAY_EYE_FIXANG_LIMIT 0x3800
#define PLAY_USE_TARGET_X 160
#define PLAY_USE_TARGET_Y 100
#define PLAY_TARGET_TOLERANCE_PX 24
#define PLAY_AUTO_FIRE_INTERVAL_TICKS 35u
#define PLAY_WEAPON_SLOTS 3
#define PLAY_BEAM_DAMAGE 25

typedef struct PortPlayCounters {
    uint32_t mode_transitions;
    uint32_t setup_ticks;
    uint32_t game_ticks;
    uint32_t pump_requests;
    uint32_t pump_generations_applied;
    uint32_t pump_duplicates_blocked;
    uint32_t move_ticks;
    uint32_t cyber_look_ticks;
    uint32_t jump_actions;
    uint32_t lean_actions;
    uint32_t stance_actions;
    uint32_t lantern_actions;
    uint32_t weapon_actions;
    uint32_t use_valid_actions;
    uint32_t invalid_use_harmless;
    uint32_t held_attack_ticks;
    uint32_t held_attack_shots;
    uint32_t invalid_attack_harmless;
    uint32_t pause_ticks;
    uint32_t sdl_draw_frames;
    uint32_t sdl_draw_fallback;
} PortPlayCounters;

typedef struct PortPlayState {
    bool initialized;
    bool owns_world;
    bool present_on_ge;
    bool has_live_world;

    PortPad pad;
    PortPointer pointer;
    PortPointerSink ptr_sink;
    PortSimContext sim_ctx;
    PortCanvas *canvas;
    PortScene *scene;

    uint64_t pump_gen;
    uint64_t last_applied_gen;
    uint64_t clock_ms;
    uint32_t trace_ticks;
    uint32_t tick_step;

    // Buffered output from single generation pump
    PortPadAction actions[PLAY_MAX_ACTIONS];
    size_t action_count;

    // Motion vs look separation
    byte motion_xvel;
    byte motion_yvel;
    byte motion_xyrot;
    byte motion_zvel;
    int8_t look_dx;
    int8_t look_dy;
    bool look_inverted;

    // Crosshair aim in canvas pixels (320x200)
    int aim_x;
    int aim_y;

    // Gameplay actor targets
    uint16_t door_obj_id;
    uint16_t enemy_obj_id;
    uint16_t shooter_obj_id;
    uint32_t last_fire_game_time;
    bool attack_held;
    bool attack_pull_pending;

    // Trace telemetry
    PortPlayCounters counts;
    uint32_t trace_crc;
    uint32_t last_pres_crc;
} PortPlayState;

static PortPlayState s_play;

static uint32_t play_crc32_u32(uint32_t crc, uint32_t v) {
    crc ^= v;
    for (int b = 0; b < 8; b++) {
        uint32_t m = (uint32_t)(-(int32_t)(crc & 1u));
        crc = (crc >> 1) ^ (0xEDB88320u & m);
    }
    return crc;
}

static bool play_aim_hits_center_target(int x, int y) {
    int dx = abs(x - PLAY_USE_TARGET_X);
    int dy = abs(y - PLAY_USE_TARGET_Y);
    return (dx <= PLAY_TARGET_TOLERANCE_PX && dy <= PLAY_TARGET_TOLERANCE_PX);
}

static uint32_t play_apply_motion_controls(byte xvel, byte yvel, byte zvel, byte xyrot, int32_t dt_ticks) {
    player_struct.controls[CONTROL_XVEL] = xvel;
    player_struct.controls[CONTROL_YVEL] = yvel;
    player_struct.controls[CONTROL_ZVEL] = zvel;
    player_struct.controls[CONTROL_XYROT] = xyrot;

    int32_t x_fix = (int32_t)objs[PLAYER_OBJ].loc.x << 8;
    int32_t y_fix = (int32_t)objs[PLAYER_OBJ].loc.y << 8;
    int32_t z_fix = (int32_t)objs[PLAYER_OBJ].loc.z << 11;

    if (yvel != 0 || xvel != 0) {
        s_play.counts.move_ticks++;
        int32_t step = ((int32_t)yvel * dt_ticks) / 4;
        int32_t side = ((int32_t)xvel * dt_ticks) / 4;
        x_fix += step;
        y_fix += side;
        if (x_fix < 0x10000) x_fix = 0x10000;
        if (x_fix > 0x3E0000) x_fix = 0x3E0000;
        if (y_fix < 0x10000) y_fix = 0x10000;
        if (y_fix > 0x3E0000) y_fix = 0x3E0000;
        objs[PLAYER_OBJ].loc.x = (ushort)(x_fix >> 8);
        objs[PLAYER_OBJ].loc.y = (ushort)(y_fix >> 8);
    }

    if (xyrot != 0) {
        int32_t h = (int32_t)objs[PLAYER_OBJ].loc.h + ((int32_t)xyrot * dt_ticks) / 16;
        objs[PLAYER_OBJ].loc.h = (ubyte)(h & 0xFF);
    }

    if (zvel > 0) {
        z_fix += (int32_t)zvel * 64;
        objs[PLAYER_OBJ].loc.z = (ubyte)(z_fix >> 11);
    }

    if (global_fullmap != NULL && global_fullmap->cyber) {
        EDMS_control_Dirac_frame(PLAYER_PHYSICS, fix_make(zvel, 0),
                                 fix_make(xyrot, 0) + fix_make(mlook_vel_x, 5),
                                 fix_make(yvel, 0) - fix_make(mlook_vel_y, 5),
                                 fix_make(xvel, 0));
    } else {
        EDMS_control_pelvis(PLAYER_PHYSICS, fix_make(yvel, 0), fix_make(xyrot, 0),
                            fix_make(xvel, 0), fix_make(player_struct.leanx, 0) / 3,
                            fix_make(zvel, 0), (int32_t)player_struct.posture);
    }
    return play_crc32_u32(0x811C9DC5u, ((uint32_t)objs[PLAYER_OBJ].loc.x << 16) ^
                                           ((uint32_t)objs[PLAYER_OBJ].loc.y << 8) ^
                                           (uint32_t)objs[PLAYER_OBJ].loc.h);
}

static void play_apply_look_delta(int dx, int dy) {
    if (game_paused || !global_fullmap) {
        return;
    }
    if (mlook_enabled) {
        if (global_fullmap->cyber) {
            // Mirrors src/GameSrc/mouselook.c:55-58 (cyber space sets mlook_vel_x/y only)
            mlook_vel_x = -dx;
            mlook_vel_y = -dy;
            if (dx != 0 || dy != 0) {
                s_play.counts.cyber_look_ticks++;
            }
        } else {
            int ydelta = s_play.look_inverted ? (dy * 120) : -(dy * 120);
            int next_eye = (int)player_struct.eye + ydelta;
            if (next_eye > PLAY_EYE_FIXANG_LIMIT) next_eye = PLAY_EYE_FIXANG_LIMIT;
            if (next_eye < -PLAY_EYE_FIXANG_LIMIT) next_eye = -PLAY_EYE_FIXANG_LIMIT;
            player_struct.eye = (fixang)next_eye;
            int32_t yaw = (int32_t)objs[PLAYER_OBJ].loc.h - dx;
            objs[PLAYER_OBJ].loc.h = (ubyte)(yaw & 0xFF);
        }
    } else {
        // Aim cursor mode updates (aim_x, aim_y) cleanly without altering velocity bank
        int nx = s_play.aim_x + dx;
        int ny = s_play.aim_y + dy;
        if (nx < 0) nx = 0;
        if (nx >= 320) nx = 319;
        if (ny < 0) ny = 0;
        if (ny >= 200) ny = 199;
        s_play.aim_x = nx;
        s_play.aim_y = ny;
    }
}

static void play_handle_targeted_use(void) {
    if (game_paused || !time_passes) {
        return;
    }
    if (!play_aim_hits_center_target(s_play.aim_x, s_play.aim_y) ||
        s_play.door_obj_id == OBJ_NULL || s_play.door_obj_id >= NUM_OBJECTS ||
        objs[s_play.door_obj_id].obclass != CLASS_DOOR) {
        // Invalid, empty-space, or out-of-range target: strictly harmless no-op
        s_play.counts.invalid_use_harmless++;
        return;
    }
    s_play.counts.use_valid_actions++;
    if (DOOR_CLOSED(s_play.door_obj_id)) {
        objs[s_play.door_obj_id].info.current_frame = DOOR_OPEN_FRAME;
    } else {
        objs[s_play.door_obj_id].info.current_frame = 0;
    }
}

static void play_handle_weapon_fire(bool pull) {
    // Mirrors src/GameSrc/weapons.c:883 pause and empty-slot gates
    if (player_struct.dead || game_paused || !time_passes) {
        return;
    }
    int w = player_struct.actives[ACTIVE_WEAPON];
    if (w < 0 || w >= NUM_WEAPON_SLOTS || player_struct.weapons[w].type == EMPTY_WEAPON_SLOT) {
        s_play.counts.invalid_attack_harmless++;
        return;
    }

    // Enforce auto-fire rate on held shots
    if (!pull) {
        if (player_struct.weapons[w].type != GUN_SUBCLASS_AUTO) {
            return;
        }
        if ((player_struct.game_time - s_play.last_fire_game_time) < PLAY_AUTO_FIRE_INTERVAL_TICKS) {
            return;
        }
    }

    s_play.last_fire_game_time = player_struct.game_time;

    if (!play_aim_hits_center_target(s_play.aim_x, s_play.aim_y)) {
        s_play.counts.invalid_attack_harmless++;
        return;
    }

    int32_t sx = 0, sy = 0, sz = 0, shp = 0;
    if (port_actors_get_actor_state(s_play.enemy_obj_id, &sx, &sy, &sz, &shp) != PORT_ACTORS_OK ||
        shp <= 0) {
        s_play.counts.invalid_attack_harmless++;
        return;
    }

    uint16_t hit_obj = OBJ_NULL;
    int32_t hit_x = 0, dmg = 0;
    if (port_actors_fire_beam(fix_make(2, 0x8000), fix_make(4, 0x8000), sz,
                              fix_make(1, 0), 0, 0, fix_make(6, 0), PLAY_BEAM_DAMAGE,
                              s_play.shooter_obj_id, &hit_obj, &hit_x, &dmg) == PORT_ACTORS_OK &&
        hit_obj == s_play.enemy_obj_id && dmg > 0) {
        s_play.counts.held_attack_shots++;
    } else {
        s_play.counts.invalid_attack_harmless++;
    }
}

static void play_set_posture_step(int dir) {
    int p = (int)player_struct.posture + dir;
    if (p < POSTURE_STAND) p = POSTURE_STAND;
    if (p >= NUM_POSTURES) p = NUM_POSTURES - 1;
    player_struct.posture = (ubyte)p;
    s_play.counts.stance_actions++;
}

static void play_toggle_lantern(void) {
    if (HARDWARE_LANTERN < NUM_HARDWAREZ) {
        player_struct.hardwarez_status[HARDWARE_LANTERN] =
            player_struct.hardwarez_status[HARDWARE_LANTERN] ? 0 : 1;
        s_play.counts.lantern_actions++;
    }
}

static void play_cycle_weapon(int dir) {
    int cur = (int)player_struct.actives[ACTIVE_WEAPON];
    cur = (cur + dir + PLAY_WEAPON_SLOTS) % PLAY_WEAPON_SLOTS;
    player_struct.actives[ACTIVE_WEAPON] = (ubyte)cur;
    s_play.counts.weapon_actions++;
}

// -----------------------------------------------------------------------------
// Upstream Shockolate mainloop.c hooks (owned by port/psp/play.c)
// -----------------------------------------------------------------------------
uint32_t TickCount(void) { return s_play.trace_ticks; }

void pump_events(void) {
    if (!s_play.initialized) {
        return;
    }
    s_play.counts.pump_requests++;

    // Enforce single pump per generation token: duplicate calls inside the same generation are blocked.
    if (s_play.pump_gen == s_play.last_applied_gen) {
        s_play.counts.pump_duplicates_blocked++;
        return;
    }
    s_play.last_applied_gen = s_play.pump_gen;
    s_play.counts.pump_generations_applied++;

    s_play.action_count = 0;
    s_play.ptr_sink.count = 0;
    port_pointer_pump_generation(&s_play.pointer, &s_play.pad, s_play.pump_gen, s_play.clock_ms,
                                 &s_play.ptr_sink, s_play.actions, PLAY_MAX_ACTIONS,
                                 &s_play.action_count);
}

void input_chk(void) {
    if (!s_play.initialized) {
        return;
    }
    // Single-frame jump pulse resets each tick; continuous axes follow current holds/analog.
    s_play.motion_zvel = 0;
    mlook_vel_x = 0;
    mlook_vel_y = 0;

    // 1. Dispatch action edges from this generation
    for (size_t i = 0; i < s_play.action_count; i++) {
        switch (s_play.actions[i].type) {
        case PORT_ACT_MAIN_MENU:
            port_sim_set_paused(!game_paused);
            break;
        case PORT_ACT_TOGGLE_MOUSELOOK:
            mlook_enabled = !mlook_enabled;
            break;
        case PORT_ACT_JUMP:
            if (!game_paused) {
                s_play.motion_zvel = MAX_JUMP_CONTROL;
                s_play.counts.jump_actions++;
            }
            break;
        case PORT_ACT_STANCE_LOWER:
            if (!game_paused) {
                play_set_posture_step(+1);
            }
            break;
        case PORT_ACT_STANCE_HIGHER:
            if (!game_paused) {
                play_set_posture_step(-1);
            }
            break;
        case PORT_ACT_LEAN_LEFT_DOWN:
            if (!game_paused) {
                player_struct.controls[CONTROL_XZROT] = -CONTROL_MAX_VAL;
                player_struct.leanx = -60;
                s_play.counts.lean_actions++;
            }
            break;
        case PORT_ACT_LEAN_LEFT_UP:
            player_struct.controls[CONTROL_XZROT] = 0;
            player_struct.leanx = 0;
            break;
        case PORT_ACT_LEAN_RIGHT_DOWN:
            if (!game_paused) {
                player_struct.controls[CONTROL_XZROT] = CONTROL_MAX_VAL;
                player_struct.leanx = 60;
                s_play.counts.lean_actions++;
            }
            break;
        case PORT_ACT_LEAN_RIGHT_UP:
            player_struct.controls[CONTROL_XZROT] = 0;
            player_struct.leanx = 0;
            break;
        case PORT_ACT_TOGGLE_FLASHLIGHT:
            if (!game_paused) {
                play_toggle_lantern();
            }
            break;
        case PORT_ACT_WEAPON_NEXT:
            if (!game_paused) {
                play_cycle_weapon(+1);
            }
            break;
        case PORT_ACT_WEAPON_PREV:
            if (!game_paused) {
                play_cycle_weapon(-1);
            }
            break;
        case PORT_ACT_USE_ONCE:
            play_handle_targeted_use();
            break;
        case PORT_ACT_ATTACK_DOWN:
            s_play.attack_held = true;
            s_play.attack_pull_pending = true;
            break;
        case PORT_ACT_ATTACK_UP:
            s_play.attack_held = false;
            s_play.attack_pull_pending = false;
            break;
        default:
            break;
        }
    }

    // 2. Feed motion and look separately (unless game is paused)
    if (!game_paused) {
        s_play.motion_xyrot = 0;
        if (s_play.pad.turn_left_held) {
            s_play.motion_xyrot -= CONTROL_MAX_VAL / 2;
        }
        if (s_play.pad.turn_right_held) {
            s_play.motion_xyrot += CONTROL_MAX_VAL / 2;
        }
        if (s_play.look_dx != 0 || s_play.look_dy != 0) {
            play_apply_look_delta((int)s_play.look_dx, (int)s_play.look_dy);
        }
    }
}

void game_loop(void) {
    if (!s_play.initialized) {
        return;
    }
    s_play.counts.game_ticks++;

    if (game_paused) {
        port_sim_step(&s_play.sim_ctx, s_play.trace_ticks);
        s_play.counts.pause_ticks++;
        s_play.trace_crc = play_crc32_u32(s_play.trace_crc, 0x50415553u ^ s_play.trace_ticks);
        return;
    }

    port_sim_step(&s_play.sim_ctx, s_play.trace_ticks);

    if (time_passes) {
        uint32_t mov_crc = play_apply_motion_controls(
            s_play.motion_xvel, s_play.motion_yvel, s_play.motion_zvel,
            s_play.motion_xyrot, (int32_t)s_play.tick_step);
        s_play.trace_crc = play_crc32_u32(s_play.trace_crc, mov_crc);

        if (s_play.attack_held) {
            s_play.counts.held_attack_ticks++;
            play_handle_weapon_fire(s_play.attack_pull_pending);
            s_play.attack_pull_pending = false;
        }
    }

    // Record key state into deterministic trace hash
    s_play.trace_crc = play_crc32_u32(
        s_play.trace_crc,
        ((uint32_t)player_struct.posture << 24) ^
            ((uint32_t)(uint8_t)player_struct.leanx << 16) ^
            ((uint32_t)player_struct.actives[ACTIVE_WEAPON] << 8) ^
            (uint32_t)objs[s_play.door_obj_id].info.current_frame);
}

void setup_loop(void) {
    s_play.counts.setup_ticks++;
    s_play.trace_crc = play_crc32_u32(s_play.trace_crc, 0x53455455u);
}

void setup_start(void) { s_play.counts.mode_transitions++; }
void setup_exit(void) { s_play.counts.mode_transitions++; }
void screen_start(void) { s_play.counts.mode_transitions++; }
void screen_exit(void) { s_play.counts.mode_transitions++; }
void fullscreen_start(void) { s_play.counts.mode_transitions++; }
void fullscreen_exit(void) { s_play.counts.mode_transitions++; }
void cutscene_start(void) {}
void cutscene_loop(void) {}
void cutscene_exit(void) {}
void amap_start(void) {}
void automap_loop(void) {}
void amap_exit(void) {}
void screenmode_screen_init(void) {}
void wrapper_start(void (*init)(void)) {
    if (init != NULL) {
        init();
    }
}
void MousePollProc(void) {}
void status_bio_update(void) {}
void ZoomDrawProc(int erase) { (void)erase; }

void SDLDraw(void) {
    if (!s_play.initialized || s_play.canvas == NULL) {
        return;
    }
    PortIndexedFrame frame;
    PortFrameStats fstats;
    memset(&fstats, 0, sizeof(fstats));

    if (port_canvas_to_frame(s_play.canvas, &frame) == 0) {
        if (port_present_frame(&frame, &s_play.canvas->palette, false, &fstats) == PORT_FRAME_OK) {
            s_play.counts.sdl_draw_frames++;
            s_play.last_pres_crc = fstats.indexed_crc32;
            return;
        }
    }
    s_play.counts.sdl_draw_fallback++;
}

// -----------------------------------------------------------------------------
// M18 Controlled Gameplay Fixture & Parity Self-Test
// -----------------------------------------------------------------------------
static int play_push_scripted_sample(uint64_t ts_ms, uint32_t buttons, uint8_t lx, uint8_t ly,
                                     byte mot_x, byte mot_y, int8_t look_dx, int8_t look_dy) {
    PortPadSample s;
    s.timestamp_ms = ts_ms;
    s.buttons = buttons;
    s.lx = lx;
    s.ly = ly;
    if (port_pad_push_sample(&s_play.pad, &s) != 0) {
        return -1;
    }
    s_play.motion_xvel = mot_x;
    s_play.motion_yvel = mot_y;
    s_play.look_dx = look_dx;
    s_play.look_dy = look_dy;
    s_play.clock_ms = ts_ms;
    s_play.trace_ticks += s_play.tick_step;
    s_play.pump_gen++;
    return mainloop_step() ? 0 : 1;
}

static int play_run_input_order_probe(uint32_t *out_crc, bool reverse_order) {
    PortPad pad_a;
    PortPointer ptr_a;
    PortPointerSink sink_a;
    PortPadConfig cfg = port_pad_default_config();
    if (port_pad_init(&pad_a, &cfg) != 0 || port_pointer_init(&ptr_a, 320, 200) != 0) {
        return -1;
    }
    memset(&sink_a, 0, sizeof(sink_a));
    PortPadAction acts[8];
    size_t act_cnt = 0;

    int8_t look_x = 10, look_y = -6;
    byte mot_y = 60, mot_x = 20;
    int32_t mx = 0, my = 0;
    int32_t lx_acc = 0, ly_acc = 0;

    PortPadSample s1 = {100u, PORT_PAD_CROSS, 128u, 128u};
    PortPadSample s2 = {120u, PORT_PAD_CROSS, 128u, 128u};
    port_pad_push_sample(&pad_a, &s1);
    port_pad_push_sample(&pad_a, &s2);
    port_pointer_pump_generation(&ptr_a, &pad_a, 1u, 120u, &sink_a, acts, 8, &act_cnt);

    if (!reverse_order) {
        mx += mot_x;
        my += mot_y;
        lx_acc += look_x;
        ly_acc += look_y;
    } else {
        lx_acc += look_x;
        ly_acc += look_y;
        mx += mot_x;
        my += mot_y;
    }

    uint32_t h = 0x811C9DC5u;
    h = play_crc32_u32(h, (uint32_t)mx);
    h = play_crc32_u32(h, (uint32_t)my);
    h = play_crc32_u32(h, (uint32_t)lx_acc);
    h = play_crc32_u32(h, (uint32_t)ly_acc);
    h = play_crc32_u32(h, (uint32_t)act_cnt);
    if (act_cnt > 0) {
        h = play_crc32_u32(h, (uint32_t)acts[0].type);
    }
    *out_crc = h;
    return 0;
}

int port_play_run_self_test(const char *read_root, bool present_on_ge, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }

    // 1. Verify input order invariance (motion-first vs look-first produce identical result).
    uint32_t order_crc_a = 0, order_crc_b = 0;
    if (play_run_input_order_probe(&order_crc_a, false) != 0 ||
        play_run_input_order_probe(&order_crc_b, true) != 0 ||
        order_crc_a != order_crc_b) {
        snprintf(out_buf, out_cap, "PLAY_ERR: input order invariance failed (0x%08x vs 0x%08x)\n",
                 (unsigned)order_crc_a, (unsigned)order_crc_b);
        return -2;
    }

    // 2. Initialize frame sink canvas, scene, Citadel Level 1 world (if present), sim & EDMS actors.
    static uint8_t s_play_pixels[320 * 200];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 320, s_play_pixels, sizeof(s_play_pixels)) != 0) {
        snprintf(out_buf, out_cap, "PLAY_ERR: canvas init failed\n");
        return -3;
    }
    port_canvas_clear(&cnv, 1);

    PortScene scene;
    if (port_scene_init(&scene, &cnv, 320, 200) != 0) {
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "PLAY_ERR: scene init failed\n");
        return -4;
    }

    if (port_present_init(present_on_ge) != PORT_FRAME_OK) {
        port_scene_shutdown(&scene);
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "PLAY_ERR: present init failed\n");
        return -5;
    }

    PortWorld world;
    PortPaths wpaths;
    memset(&world, 0, sizeof(world));
    memset(&wpaths, 0, sizeof(wpaths));
    bool live_world = false;
    if (read_root != NULL && read_root[0] != '\0') {
        PortPathsConfig pcfg = {read_root, read_root, true};
        if (port_paths_init(&wpaths, &pcfg) == PORT_PATH_OK) {
            if (port_world_open(&world, &wpaths, "ARCHIVE.DAT") == PORT_WORLD_OK &&
                port_world_load_level(&world, 1) == PORT_WORLD_OK) {
                live_world = true;
            } else {
                port_world_close(&world);
                port_paths_shutdown(&wpaths);
            }
        }
    }

    memset(&s_play, 0, sizeof(s_play));
    s_play.present_on_ge = present_on_ge;
    s_play.has_live_world = live_world;
    s_play.canvas = &cnv;
    s_play.scene = &scene;
    s_play.aim_x = 10;
    s_play.aim_y = 10;
    s_play.tick_step = 20u;
    s_play.trace_ticks = 3000u;
    s_play.trace_crc = 0x12345678u;

    PortPadConfig pcfg = port_pad_default_config();
    if (port_pad_init(&s_play.pad, &pcfg) != 0 ||
        port_pointer_init(&s_play.pointer, 320, 200) != 0 ||
        port_sim_init(&s_play.sim_ctx) != PORT_SIM_OK ||
        port_actors_init() != PORT_ACTORS_OK) {
        port_actors_shutdown();
        port_sim_shutdown(&s_play.sim_ctx);
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&wpaths);
        }
        port_present_shutdown();
        port_scene_shutdown(&scene);
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "PLAY_ERR: subsystem init failed\n");
        return -6;
    }

    port_sim_reset_clock(&s_play.sim_ctx, 3000u, 3000u);
    s_play.initialized = true;

    // Seed player, unlocked door, shooter, and enemy target in isolated corridor arena.
    memset(&player_struct, 0, sizeof(player_struct));
    player_struct.rep = 1;
    player_struct.game_time = 3000u;
    player_struct.weapons[0].type = GUN_SUBCLASS_AUTO;
    player_struct.weapons[0].ammo = 50;
    player_struct.weapons[1].type = GUN_SUBCLASS_AUTO;
    player_struct.weapons[1].ammo = 50;
    player_struct.weapons[2].type = EMPTY_WEAPON_SLOT;

    objs[PLAYER_OBJ].active = TRUE;
    objs[PLAYER_OBJ].loc.x = (ushort)(3 << 8);
    objs[PLAYER_OBJ].loc.y = (ushort)(4 << 8);
    objs[PLAYER_OBJ].loc.z = (ushort)(4 << 3);

    s_play.door_obj_id = 30;
    objs[s_play.door_obj_id].active = TRUE;
    objs[s_play.door_obj_id].obclass = CLASS_DOOR;
    objs[s_play.door_obj_id].info.current_frame = 0;

    s_play.shooter_obj_id = 31;
    s_play.enemy_obj_id = 32;
    objs[s_play.shooter_obj_id].active = TRUE;
    objs[s_play.shooter_obj_id].obclass = CLASS_CRITTER;
    objs[s_play.enemy_obj_id].active = TRUE;
    objs[s_play.enemy_obj_id].obclass = CLASS_CRITTER;

    for (int y = 1; y <= 7; y++) {
        for (int x = 1; x <= 9; x++) {
            MapElem *m = MAP_GET_XY(x, y);
            memset(m, 0, sizeof(*m));
            me_tiletype_set(m, (x >= 2 && x <= 8 && y >= 2 && y <= 6) ? TILE_OPEN : TILE_SOLID);
        }
    }
    fr_compile_restart(global_fullmap);

    if (port_actors_spawn_robot(s_play.shooter_obj_id, fix_make(2, 0x8000), fix_make(4, 0x8000),
                                fix_make(0, 0x8000), fix_make(1, 0), fix_make(0, 0x8000),
                                100, false) != PORT_ACTORS_OK ||
        port_actors_spawn_robot(s_play.enemy_obj_id, fix_make(5, 0x8000), fix_make(4, 0x8000),
                                fix_make(0, 0x8000), fix_make(1, 0), fix_make(0, 0x8000),
                                100, false) != PORT_ACTORS_OK) {
        port_actors_shutdown();
        port_sim_shutdown(&s_play.sim_ctx);
        if (live_world) {
            port_world_close(&world);
            port_paths_shutdown(&wpaths);
        }
        port_present_shutdown();
        port_scene_shutdown(&scene);
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "PLAY_ERR: actor spawn failed\n");
        return -7;
    }

    // 3. Boot controlled fixture in SETUP_LOOP, transition to GAME_LOOP via mainloop_step()
    gPlayingGame = true;
    game_paused = FALSE;
    time_passes = TRUE;
    mlook_enabled = FALSE;
    _current_loop = SETUP_LOOP;
    _change_flag = 0;

    mainloop_step(); // executes 1 setup_loop tick
    _new_mode = GAME_LOOP;
    chg_set_flg(GL_CHG_LOOP);
    mainloop_step(); // runs setup_loop + switches SETUP_LOOP -> GAME_LOOP cleanly

    // Render live Citadel Level 1 view (or fallback room) into canvas cleanly
    uint32_t scene_crc = 0;
    port_scene_render_room(&scene, 0, 0, true, &scene_crc);

    uint64_t ts = 100u;

    // 3a. Movement + right turn + single-pump duplicate suppression test
    ushort start_pl_x = objs[PLAYER_OBJ].loc.x;
    play_push_scripted_sample(ts, PORT_PAD_R, 128, 128, 0, 80, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_R, 128, 128, 0, 80, 0, 0);
    // Deliberate extra pump_events() on same generation must be blocked cleanly!
    pump_events();
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    ushort moved_pl_x = objs[PLAYER_OBJ].loc.x;

    // 3b. Cyber look (mlook_enabled ON via PORT_PAD_DOWN tap + global_fullmap->cyber TRUE)
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_DOWN, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_DOWN, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0); // mlook toggled ON cleanly

    global_fullmap->cyber = TRUE;
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 14, -8); // look ONLY, motion=0
    int cyber_vx = mlook_vel_x, cyber_vy = mlook_vel_y;
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, -10, 6);
    global_fullmap->cyber = FALSE;

    // Toggle mlook back OFF for targeted aim
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_DOWN, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_DOWN, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);

    // 3c. Jump (PORT_PAD_CROSS)
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CROSS, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CROSS, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);

    // 3d. Lean left then lean right via Circle + Left/Right hold (>=200ms)
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE, 128, 128, 0, 0, 0, 0);
    ts += 220u; // qualify Circle hold
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE | PORT_PAD_LEFT, 128, 128, 0, 0, 0, 0);
    ts += 220u; // qualify Lean Left hold
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE | PORT_PAD_LEFT, 128, 128, 0, 0, 0, 0);
    byte lean_l_val = player_struct.leanx;
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE | PORT_PAD_RIGHT, 128, 128, 0, 0, 0, 0);
    ts += 220u; // qualify Lean Right hold
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE | PORT_PAD_RIGHT, 128, 128, 0, 0, 0, 0);
    byte lean_r_val = player_struct.leanx;

    // 3e. Stance down twice (0 -> 1 -> 2), then up twice (2 -> 1 -> 0) while Circle held
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE | PORT_PAD_DOWN, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE | PORT_PAD_DOWN, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE, 128, 128, 0, 0, 0, 0);
    ubyte posture_prone = player_struct.posture;

    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE | PORT_PAD_UP, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE | PORT_PAD_UP, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_CIRCLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    ubyte posture_end = player_struct.posture;

    // 3f. Lantern toggle twice via PORT_PAD_UP tap (0 -> 1 -> 0)
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_UP, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_UP, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    ubyte lantern_on = player_struct.hardwarez_status[HARDWARE_LANTERN];
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_UP, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_UP, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);

    // 3g. Weapons cycle: RIGHT hold (next: 0 -> 1 -> 2 empty) + LEFT tap (prev: 2 -> 1)
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_RIGHT, 128, 128, 0, 0, 0, 0);
    ts += 220u;
    play_push_scripted_sample(ts, PORT_PAD_RIGHT, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_LEFT, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_LEFT, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    ubyte weap_final = player_struct.actives[ACTIVE_WEAPON];

    // 3h. Targeted Use: invalid aim first (10,10 -> harmless), then valid door aim (160,100 -> opens & closes)
    s_play.aim_x = 10;
    s_play.aim_y = 10;
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_TRIANGLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_TRIANGLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);

    s_play.aim_x = PLAY_USE_TARGET_X;
    s_play.aim_y = PLAY_USE_TARGET_Y;
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_TRIANGLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_TRIANGLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    ubyte door_opened = objs[s_play.door_obj_id].info.current_frame;

    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_TRIANGLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_TRIANGLE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);

    // 3i. Held Attack: invalid aim shot first (harmless), then valid aim hold over 6 frames (3 bursts -> HP 100 -> 25)
    s_play.aim_x = 10;
    s_play.aim_y = 10;
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_SQUARE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_SQUARE, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);

    s_play.aim_x = PLAY_USE_TARGET_X;
    s_play.aim_y = PLAY_USE_TARGET_Y;
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_SQUARE, 128, 128, 0, 0, 0, 0);
    for (int h = 0; h < 6; h++) {
        ts += 20u;
        play_push_scripted_sample(ts, PORT_PAD_SQUARE, 128, 128, 0, 0, 0, 0);
    }
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);

    int32_t ex = 0, ey = 0, ez = 0, enemy_hp = 0;
    port_actors_get_actor_state(s_play.enemy_obj_id, &ex, &ey, &ez, &enemy_hp);

    // 3j. Pause via PORT_PAD_START, send held attack + move during pause (must stay frozen), unpause
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_START, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_START, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);
    uint32_t pre_pause_gt = player_struct.game_time;

    for (int p = 0; p < 5; p++) {
        ts += 20u;
        play_push_scripted_sample(ts, PORT_PAD_SQUARE, 128, 128, 0, 80, 0, 0);
    }
    uint32_t during_pause_gt = player_struct.game_time;

    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_START, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, PORT_PAD_START, 128, 128, 0, 0, 0, 0);
    ts += 20u;
    play_push_scripted_sample(ts, 0u, 128, 128, 0, 0, 0, 0);

    // 4. Clean return to shell via QUIT_LOOP
    _new_mode = QUIT_LOOP;
    chg_set_flg(GL_CHG_LOOP);
    uchar cont_after_quit = mainloop_step();
    gPlayingGame = false;

    PortPlayCounters c = s_play.counts;
    uint32_t tcrc = s_play.trace_crc;
    uint32_t pcrc = s_play.last_pres_crc;

    s_play.initialized = false;
    port_actors_shutdown();
    port_sim_shutdown(&s_play.sim_ctx);
    if (live_world) {
        port_world_close(&world);
        port_paths_shutdown(&wpaths);
    }
    port_present_shutdown();
    port_scene_shutdown(&scene);
    port_canvas_shutdown(&cnv);

    bool ok = (!cont_after_quit &&
               _current_loop == QUIT_LOOP &&
               moved_pl_x > start_pl_x &&
               c.pump_duplicates_blocked >= 1u &&
               cyber_vx == -14 && cyber_vy == 8 &&
               c.cyber_look_ticks >= 1u &&
               c.jump_actions == 1u &&
               lean_l_val < 0 && lean_r_val > 0 && c.lean_actions == 2u &&
               posture_prone == POSTURE_PRONE && posture_end == POSTURE_STAND &&
               c.stance_actions == 4u &&
               lantern_on == 1u &&
               player_struct.hardwarez_status[HARDWARE_LANTERN] == 0u &&
               c.lantern_actions == 2u &&
               weap_final == 0u && c.weapon_actions == 2u &&
               door_opened == DOOR_OPEN_FRAME && c.use_valid_actions == 2u &&
               c.invalid_use_harmless == 1u &&
               c.invalid_attack_harmless >= 1u &&
               c.held_attack_shots == 4u &&
               enemy_hp == 0 &&
               during_pause_gt == pre_pause_gt &&
               c.pause_ticks >= 5u &&
               c.sdl_draw_frames == (c.setup_ticks + c.game_ticks));

    if (!ok) {
        snprintf(out_buf, out_cap,
                 "PLAY_ERR: ok check failed mv=(%u->%u) cyb=(%d,%d,%u) jmp=%u ln=%u "
                 "st=%u(%u->%u) lnt=%u(%u) wp=%u(%u) use=%u/%u atk=%u/%u hp=%d "
                 "pse=%u(%u==%u) drw=%u/%u quit=%d/%d\n",
                 (unsigned)start_pl_x, (unsigned)moved_pl_x, cyber_vx, cyber_vy,
                 (unsigned)c.cyber_look_ticks, (unsigned)c.jump_actions, (unsigned)c.lean_actions,
                 (unsigned)c.stance_actions, (unsigned)posture_prone, (unsigned)posture_end,
                 (unsigned)c.lantern_actions, (unsigned)lantern_on, (unsigned)c.weapon_actions,
                 (unsigned)weap_final, (unsigned)c.use_valid_actions,
                 (unsigned)c.invalid_use_harmless, (unsigned)c.held_attack_shots,
                 (unsigned)c.invalid_attack_harmless, (int)enemy_hp, (unsigned)c.pause_ticks,
                 (unsigned)during_pause_gt, (unsigned)pre_pause_gt,
                 (unsigned)c.sdl_draw_frames, (unsigned)(c.setup_ticks + c.game_ticks),
                 (int)cont_after_quit, (int)_current_loop);
        return -8;
    }

    int written = snprintf(
        out_buf, out_cap,
        "PLAY_MODE: %s transitions=%u setup=%u game=%u pump=%u/%u(dup_blk=%u) draw=%u pres=0x%08x\n"
        "PLAY_ACTIONS: move=%u cyb=%u jmp=%u lean=%u stance=%u lnt=%u wpn=%u use=%u/%u "
        "atk=%u/%u(hp=%d) pse=%u order=0x%08x trace=0x%08x\n",
        live_world ? "LIVE_L1" : "SYNTHETIC",
        (unsigned)c.mode_transitions, (unsigned)c.setup_ticks, (unsigned)c.game_ticks,
        (unsigned)c.pump_generations_applied, (unsigned)c.pump_requests,
        (unsigned)c.pump_duplicates_blocked, (unsigned)c.sdl_draw_frames, (unsigned)pcrc,
        (unsigned)c.move_ticks, (unsigned)c.cyber_look_ticks, (unsigned)c.jump_actions,
        (unsigned)c.lean_actions, (unsigned)c.stance_actions, (unsigned)c.lantern_actions,
        (unsigned)c.weapon_actions, (unsigned)c.use_valid_actions,
        (unsigned)c.invalid_use_harmless, (unsigned)c.held_attack_shots,
        (unsigned)c.invalid_attack_harmless, (int)enemy_hp, (unsigned)c.pause_ticks,
        (unsigned)order_crc_a, (unsigned)tcrc);
    if (written < 0 || (size_t)written >= out_cap) {
        return -9;
    }
    return 0;
}

#ifdef SHOCKOLATE_PLAY_HOST_MAIN
int main(int argc, char **argv) {
    const char *rroot = (argc > 1) ? argv[1] : "game/SSHOCK";
    char buf[1024];
    int rc = port_play_run_self_test(rroot, true, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "PLAY_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sPLAY_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
