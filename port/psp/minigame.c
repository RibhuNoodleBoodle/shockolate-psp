#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "2d.h"
#include "lg.h"
#include "lg_types.h"
#include "port/frame.h"
#include "port/pad.h"
#include "port/pointer.h"
#include "port/psp/canvas.h"
#include "port/psp/ge.h"

#define PORT_MG_OK 0
#define PORT_MG_ERR_INVALID -1
#define PORT_MG_ERR_STATE -2

// Dimensions matching src/GameSrc/Headers/mfddims.h & src/GameSrc/mfdgames.c
#define MG_MFD_X 237
#define MG_MFD_Y 139
#define MG_VIEW_W 74
#define MG_VIEW_H 58
#define MG_PLY_XRAD 6
#define MG_CMP_XRAD 6
#define MG_PADDLE_YRAD 2
#define MG_BALL_XRAD 3
#define MG_BALL_YRAD 2
#define MG_BORDER 3
#define MG_SWEET_SPOT 2
#define MG_XDIR_MAX 7

typedef enum PortMinigameMode {
    PORT_MG_MODE_PONG = 0,
    PORT_MG_MODE_MCOM = 1,
    PORT_MG_MODE_MENU = 8
} PortMinigameMode;

typedef struct PortPongState {
    int ball_x;
    int ball_y;
    int dir_x;
    int dir_y;
    int p_pos;
    int p_spd;
    int c_pos;
    int c_spd;
    uint8_t p_score;
    uint8_t c_score;
    uint8_t bounces;
    uint8_t game_won;
} PortPongState;

typedef struct PortMcomState {
    uint8_t lmissiles;
    uint8_t rmissiles;
    uint32_t left_shots;
    uint32_t right_shots;
    int last_x;
    int last_y;
    int last_side; // 1 = left (unmodified), 2 = right (Triangle modified)
} PortMcomState;

typedef struct PortMinigameSys {
    bool initialized;
    PortPad pad;
    PortPointer pointer;
    PortPointerSink sink;
    uint64_t next_gen;

    PortMinigameMode mode;
    bool in_minigame_owner;
    PortPongState pong;
    PortMcomState mcom;
    uint32_t rng_state;

    // Verification counters
    uint32_t pong_ticks;
    uint32_t mod_clicks;
    uint32_t unmod_clicks;
    uint32_t circle_stops;
    uint32_t gamesmenu_stops;
    uint32_t mfd_parent_pops;
    uint32_t right_conflicts_blocked;
    uint32_t trace_crc;
} PortMinigameSys;

static uint32_t mg_crc32_u32(uint32_t crc, uint32_t v) {
    crc ^= v;
    for (int i = 0; i < 8; i++) {
        uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
        crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
    return crc;
}

static uint32_t mg_next_rand(PortMinigameSys *sys) {
    sys->rng_state = sys->rng_state * 1664525u + 1013904223u;
    return (sys->rng_state >> 16) & 0x7FFFu;
}

static int mg_clamp(int v, int lo, int hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static int mg_new_x_dir(int paddle_loc, int ball_loc) {
    int x_dir = (ball_loc - paddle_loc) / 2;
    if (x_dir < 0) {
        if (x_dir >= -MG_SWEET_SPOT) {
            x_dir = 0;
        } else if (x_dir < -MG_XDIR_MAX) {
            x_dir = -MG_XDIR_MAX;
        } else {
            x_dir++;
        }
    } else if (x_dir > 0) {
        if (x_dir <= MG_SWEET_SPOT) {
            x_dir = 0;
        } else if (x_dir > MG_XDIR_MAX) {
            x_dir = MG_XDIR_MAX;
        } else {
            x_dir--;
        }
    }
    return x_dir;
}

// Mirrors src/GameSrc/mfdgames.c games_init_pong()
static void mg_init_pong(PortMinigameSys *sys) {
    memset(&sys->pong, 0, sizeof(sys->pong));
    sys->pong.p_pos = MG_VIEW_W / 2;
    sys->pong.c_pos = MG_VIEW_W / 2;
    sys->pong.ball_x = MG_VIEW_W / 2;
    sys->pong.ball_y = MG_VIEW_H / 2;
    sys->pong.dir_x = 1;
    sys->pong.dir_y = 2; // serve down toward player paddle first
}

// Mirrors src/GameSrc/mfdgames.c games_init_mcom()
static void mg_init_mcom(PortMinigameSys *sys) {
    memset(&sys->mcom, 0, sizeof(sys->mcom));
    sys->mcom.lmissiles = 30;
    sys->mcom.rmissiles = 30;
}

// Mirrors src/GameSrc/mfdgames.c mfd_games_stop_to_menu() (stop once back to GAME_MODE_MENU)
static bool mg_stop_to_menu(PortMinigameSys *sys, uint64_t ts_ms) {
    if (sys == NULL || !sys->initialized || sys->mode == PORT_MG_MODE_MENU) {
        return false;
    }
    sys->mode = PORT_MG_MODE_MENU;
    if (sys->in_minigame_owner && sys->pointer.depth > 1) {
        port_pointer_pop_owner(&sys->pointer, &sys->pad, ts_ms, &sys->sink);
        sys->in_minigame_owner = false;
    }
    sys->trace_crc = mg_crc32_u32(sys->trace_crc, 0x57090001u);
    return true;
}

// Mirrors src/GameSrc/mfdgames.c games_handle_pong()
static void mg_pong_aim(PortPongState *ps, int abs_x, int abs_y) {
    int lx = abs_x - MG_MFD_X;
    int ly = abs_y - MG_MFD_Y;
    int diff = lx - ps->p_pos;
    int adiff = (diff < 0) ? -diff : diff;
    int spd = adiff / MG_PLY_XRAD + 1;
    if (spd > 3) {
        spd = 3;
    }
    if (lx + 10 < 0 || ly + 10 < 0 || lx >= MG_VIEW_W + 10 || ly >= MG_VIEW_H + 10) {
        ps->p_spd = 0;
        return;
    }
    if (ps->p_pos == lx) {
        ps->p_spd = 0;
    } else if (ps->p_pos > lx) {
        ps->p_spd = -spd;
    } else {
        ps->p_spd = spd;
    }
}

// Mirrors src/GameSrc/mfdgames.c games_run_pong()
static void mg_pong_tick(PortMinigameSys *sys) {
    PortPongState *ps = &sys->pong;
    if ((ps->dir_x | ps->dir_y) == 0) {
        int serve_speed = (ps->c_score + ps->p_score) / 8 + 1;
        ps->ball_y = MG_VIEW_H / 2;
        ps->dir_x = 0;
        ps->dir_y = ((int)(mg_next_rand(sys) % 3u) - 1) * serve_speed;
        if (ps->dir_y == 0) {
            ps->dir_y = -serve_speed;
        }
        ps->ball_x = (ps->dir_y < 0) ? ps->c_pos : ps->p_pos;
    }

    int c_des_spd = 0;
    if (ps->dir_y < 0) {
        if (ps->c_pos < ps->ball_x - MG_CMP_XRAD) {
            c_des_spd = ((ps->ball_x - ps->c_pos) >> 4) + 1;
        } else if (ps->c_pos > ps->ball_x + MG_CMP_XRAD) {
            c_des_spd = -(((ps->c_pos - ps->ball_x) >> 4) + 1);
        }
    }
    if (ps->c_spd > c_des_spd) {
        ps->c_spd--;
    } else if (ps->c_spd < c_des_spd) {
        ps->c_spd++;
    }

    ps->ball_x += ps->dir_x;
    ps->ball_y += ps->dir_y;
    ps->p_pos = mg_clamp(ps->p_pos + ps->p_spd, MG_PLY_XRAD, MG_VIEW_W - 1 - MG_PLY_XRAD);
    ps->c_pos = mg_clamp(ps->c_pos + ps->c_spd, MG_CMP_XRAD, MG_VIEW_W - 1 - MG_CMP_XRAD);

    if (ps->ball_x < MG_BALL_XRAD) {
        ps->ball_x = MG_BALL_XRAD + (MG_BALL_XRAD - ps->ball_x);
        ps->dir_x = -ps->dir_x;
        ps->bounces++;
    }
    if (ps->ball_x > MG_VIEW_W - 1 - MG_BALL_XRAD) {
        ps->ball_x = MG_VIEW_W - 1 - MG_BALL_XRAD -
                     (MG_BALL_XRAD - (MG_VIEW_W - 1 - ps->ball_x));
        ps->dir_x = -ps->dir_x;
        ps->bounces++;
    }

    if (ps->dir_y >= 0) {
        if (ps->ball_y - MG_BALL_YRAD > MG_VIEW_H - MG_BORDER) {
            ps->dir_x = 0;
            ps->dir_y = 0;
            if (++ps->c_score >= 7) {
                ps->game_won = 1;
            }
        } else if (ps->ball_y > MG_VIEW_H - MG_BORDER - MG_PADDLE_YRAD * 2 - MG_BALL_YRAD) {
            if (ps->ball_x + MG_BALL_XRAD >= ps->p_pos - MG_PLY_XRAD &&
                ps->ball_x - MG_BALL_XRAD <= ps->p_pos + MG_PLY_XRAD) {
                int nxdir = mg_new_x_dir(ps->p_pos, ps->ball_x);
                ps->dir_y = -ps->dir_y;
                ps->dir_x = (nxdir - ps->dir_x) >> 1;
                ps->bounces++;
            }
        }
    } else {
        if (ps->ball_y + MG_BALL_YRAD < MG_BORDER) {
            ps->dir_x = 0;
            ps->dir_y = 0;
            if (++ps->p_score >= 7) {
                ps->game_won = 1;
            }
        } else if (ps->ball_y < MG_BORDER + MG_PADDLE_YRAD * 2 + MG_BALL_YRAD) {
            if (ps->ball_x + MG_BALL_XRAD >= ps->c_pos - MG_CMP_XRAD &&
                ps->ball_x - MG_BALL_XRAD <= ps->c_pos + MG_CMP_XRAD) {
                int nxdir = mg_new_x_dir(ps->c_pos, ps->ball_x);
                ps->dir_y = -ps->dir_y;
                ps->dir_x = (nxdir - ps->dir_x) >> 1;
                ps->bounces++;
            }
        }
    }

    sys->pong_ticks++;
    sys->trace_crc = mg_crc32_u32(
        sys->trace_crc, ((uint32_t)(uint8_t)ps->ball_x << 24) ^
                            ((uint32_t)(uint8_t)ps->ball_y << 16) ^
                            ((uint32_t)(uint8_t)ps->p_pos << 8) ^ (uint32_t)ps->bounces);
}

static int mg_init_sys(PortMinigameSys *sys) {
    if (sys == NULL) {
        return PORT_MG_ERR_INVALID;
    }
    memset(sys, 0, sizeof(*sys));
    PortPadConfig pcfg = port_pad_default_config();
    if (port_pad_init(&sys->pad, &pcfg) != 0) {
        return PORT_MG_ERR_STATE;
    }
    if (port_pointer_init(&sys->pointer, 320, 200) != 0) {
        return PORT_MG_ERR_STATE;
    }
    sys->rng_state = 0x20C0FFEEu;
    sys->mode = PORT_MG_MODE_MENU;
    sys->trace_crc = 0xA1B2C3D4u;
    // Outer MFD UI owner sits underneath active minigame owner
    port_pointer_push_owner(&sys->pointer, &sys->pad, PORT_PTR_OWNER_MFD, PORT_CTX_UI, 0u,
                            &sys->sink);
    sys->initialized = true;
    return PORT_MG_OK;
}

static void mg_start_mode(PortMinigameSys *sys, PortMinigameMode mode, uint64_t ts_ms) {
    if (sys == NULL || !sys->initialized) {
        return;
    }
    if (mode == PORT_MG_MODE_MENU) {
        mg_stop_to_menu(sys, ts_ms);
        return;
    }
    if (!sys->in_minigame_owner) {
        port_pointer_push_owner(&sys->pointer, &sys->pad, PORT_PTR_OWNER_MINIGAME,
                                PORT_CTX_MINIGAME, ts_ms, &sys->sink);
        sys->in_minigame_owner = true;
    }
    sys->mode = mode;
    if (mode == PORT_MG_MODE_PONG) {
        mg_init_pong(sys);
    } else if (mode == PORT_MG_MODE_MCOM) {
        mg_init_mcom(sys);
    }
    sys->trace_crc = mg_crc32_u32(sys->trace_crc, 0x700u + (uint32_t)mode);
}

static int mg_step_sample(PortMinigameSys *sys, uint64_t ts_ms, uint32_t buttons, uint8_t lx,
                          uint8_t ly, int set_x, int set_y, bool force_aim, bool step_pong) {
    if (sys == NULL || !sys->initialized) {
        return PORT_MG_ERR_INVALID;
    }
    PortPadSample sample;
    sample.timestamp_ms = ts_ms;
    sample.buttons = buttons;
    sample.lx = lx;
    sample.ly = ly;
    if (port_pad_push_sample(&sys->pad, &sample) != 0) {
        return PORT_MG_ERR_STATE;
    }

    if (force_aim && sys->pointer.depth > 0) {
        PortPointerOwnerState *st = &sys->pointer.stack[sys->pointer.depth - 1];
        st->x = mg_clamp(set_x, 0, 319);
        st->y = mg_clamp(set_y, 0, 199);
        st->frac_x = (float)st->x;
        st->frac_y = (float)st->y;
    }

    sys->sink.count = 0;
    // In MFD menu, right taps inside the MFD bounds are handled locally (no accidental pop)
    sys->sink.auto_handle_right_tap = (sys->mode == PORT_MG_MODE_MENU);

    PortPadAction gp_acts[16];
    size_t gp_cnt = 0;
    sys->next_gen++;
    port_pointer_pump_generation(&sys->pointer, &sys->pad, sys->next_gen, ts_ms, &sys->sink,
                                 gp_acts, 16, &gp_cnt);

    bool stopped_this_step = false;
    for (size_t i = 0; i < sys->sink.count; i++) {
        const PortPointerEvent *ev = &sys->sink.events[i];
        int rx = ev->x - MG_MFD_X;
        int ry = ev->y - MG_MFD_Y;

        switch (ev->type) {
        case PORT_PTR_EV_MINIGAME_STOP:
            // Stop once cleanly: never double-stop or pop the outer MFD owner on right-click overlap
            if (!stopped_this_step && mg_stop_to_menu(sys, ts_ms)) {
                sys->circle_stops++;
                stopped_this_step = true;
            } else {
                sys->right_conflicts_blocked++;
            }
            break;

        case PORT_PTR_EV_CANCEL_UNHANDLED:
            // When in MFD menu, auto_handle_right_tap=true blocks unhandled parent pop; count any leak
            sys->mfd_parent_pops++;
            break;

        case PORT_PTR_EV_RIGHT_DOWN:
        case PORT_PTR_EV_RIGHT_UP:
            if (sys->mode != PORT_MG_MODE_MENU) {
                // Inside MINIGAME owner, raw right click must not pass as unhandled UI cancel
                sys->right_conflicts_blocked++;
            }
            break;

        case PORT_PTR_EV_LEFT_DOWN:
            // GamesMenu clickbox (1,1)-(6,6) relative to MFD view returns to menu
            if (sys->mode != PORT_MG_MODE_MENU && rx >= 1 && rx <= 6 && ry >= 1 && ry <= 6) {
                if (mg_stop_to_menu(sys, ts_ms)) {
                    sys->gamesmenu_stops++;
                    stopped_this_step = true;
                }
            } else if (sys->mode == PORT_MG_MODE_MCOM && rx >= 0 && rx < MG_VIEW_W && ry >= 0 &&
                       ry < MG_VIEW_H) {
                // Unmodified left click (modifiers == 0) -> LEFT missile base (mfdgames.c:1442)
                sys->unmod_clicks++;
                if (sys->mcom.lmissiles > 0) {
                    sys->mcom.lmissiles--;
                    sys->mcom.left_shots++;
                    sys->mcom.last_x = rx;
                    sys->mcom.last_y = ry;
                    sys->mcom.last_side = 1;
                    sys->trace_crc = mg_crc32_u32(sys->trace_crc, 0x4C00u | (uint32_t)rx);
                }
            }
            break;

        case PORT_PTR_EV_MOD_LEFT_DOWN:
            // Forwarded via Triangle -> modifiers != 0 -> RIGHT missile base (mfdgames.c:1443)
            if (sys->mode == PORT_MG_MODE_MCOM && rx >= 0 && rx < MG_VIEW_W && ry >= 0 &&
                ry < MG_VIEW_H) {
                sys->mod_clicks++;
                if (sys->mcom.rmissiles > 0) {
                    sys->mcom.rmissiles--;
                    sys->mcom.right_shots++;
                    sys->mcom.last_x = rx;
                    sys->mcom.last_y = ry;
                    sys->mcom.last_side = 2;
                    sys->trace_crc = mg_crc32_u32(sys->trace_crc, 0x5200u | (uint32_t)rx);
                }
            }
            break;

        default:
            break;
        }
    }

    if (sys->mode == PORT_MG_MODE_PONG && step_pong && sys->pointer.depth > 0) {
        const PortPointerOwnerState *st = &sys->pointer.stack[sys->pointer.depth - 1];
        mg_pong_aim(&sys->pong, st->x, st->y);
        mg_pong_tick(sys);
    }
    return PORT_MG_OK;
}

static void mg_draw_rect(PortCanvas *cnv, int x0, int y0, int w, int h, uint8_t color) {
    port_canvas_draw_rect(cnv, (short)x0, (short)y0, (short)(x0 + w), (short)(y0 + h), color);
}

static void mg_render_snapshot(const PortMinigameSys *sys, PortCanvas *cnv, bool present_on_ge,
                               uint32_t *out_crc) {
    port_canvas_clear(cnv, 1);
    mg_draw_rect(cnv, MG_MFD_X, MG_MFD_Y, MG_VIEW_W, MG_VIEW_H, 16);
    // GamesMenu stop clickbox (1,1)-(6,6)
    mg_draw_rect(cnv, MG_MFD_X + 1, MG_MFD_Y + 1, 5, 5, 48);

    // Draw Pong paddles and ball on the indexed MFD region
    mg_draw_rect(cnv, MG_MFD_X + sys->pong.c_pos - MG_CMP_XRAD, MG_MFD_Y + MG_BORDER,
                 MG_CMP_XRAD * 2, MG_PADDLE_YRAD * 2, 95);
    mg_draw_rect(cnv, MG_MFD_X + sys->pong.p_pos - MG_PLY_XRAD,
                 MG_MFD_Y + MG_VIEW_H - MG_BORDER - MG_PADDLE_YRAD * 2, MG_PLY_XRAD * 2,
                 MG_PADDLE_YRAD * 2, 127);
    mg_draw_rect(cnv, MG_MFD_X + sys->pong.ball_x - 2, MG_MFD_Y + sys->pong.ball_y - 2, 4, 4, 127);

    if (sys->pointer.depth > 0) {
        const PortPointerOwnerState *pt = &sys->pointer.stack[sys->pointer.depth - 1];
        port_canvas_draw_cursor(cnv, (short)pt->x, (short)pt->y, 127, 2);
    }

    PortIndexedFrame pf;
    PortFrameStats fstats;
    memset(&fstats, 0, sizeof(fstats));
    if (port_canvas_to_frame(cnv, &pf) == 0 &&
        port_present_frame(&pf, &cnv->palette, false, &fstats) == PORT_FRAME_OK) {
        if (out_crc != NULL) {
            (void)present_on_ge;
            *out_crc = fstats.indexed_crc32;
        }
    }
}

int port_minigame_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }
    if (mg_init_sys(NULL) != PORT_MG_ERR_INVALID ||
        mg_step_sample(NULL, 0, 0, 128, 128, 0, 0, false, false) != PORT_MG_ERR_INVALID) {
        snprintf(out_buf, out_cap, "MG_ERR: null guard failed\n");
        return -2;
    }

    static uint8_t s_mg_pixels[320 * 200];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 320, s_mg_pixels, sizeof(s_mg_pixels)) != 0) {
        snprintf(out_buf, out_cap, "MG_ERR: canvas init failed\n");
        return -3;
    }
    if (port_present_init(present_on_ge) != PORT_FRAME_OK) {
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "MG_ERR: present init failed\n");
        return -4;
    }

    PortMinigameSys sys;
    if (mg_init_sys(&sys) != PORT_MG_OK) {
        port_present_shutdown();
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "MG_ERR: sys init failed\n");
        return -5;
    }

    // 1. Play Pong: aim paddle across MFD playfield via analog pointer + verify paddle/ball/bounces
    uint64_t ts = 100u;
    mg_start_mode(&sys, PORT_MG_MODE_PONG, ts);
    int initial_p_pos = sys.pong.p_pos;
    int target_x[3] = {MG_MFD_X + 52, MG_MFD_X + 28, MG_MFD_X + 40};
    for (int step = 0; step < 30; step++) {
        ts += 20u;
        int ax = target_x[step / 10];
        mg_step_sample(&sys, ts, 0u, 128u, 128u, ax, MG_MFD_Y + 30, true, true);
    }
    uint32_t pres_crc = 0;
    mg_render_snapshot(&sys, &cnv, present_on_ge, &pres_crc);

    bool pong_ok = (sys.mode == PORT_MG_MODE_PONG && sys.pong_ticks == 30u &&
                    sys.pong.p_pos != initial_p_pos && sys.pong.bounces >= 1u);

    // 2. Test long-hold Circle (>= 250ms) inside Pong -> must NOT stop minigame!
    ts += 20u;
    mg_step_sample(&sys, ts, PORT_PAD_CIRCLE, 128u, 128u, MG_MFD_X + 40, MG_MFD_Y + 30, true, false);
    ts += 20u;
    mg_step_sample(&sys, ts, PORT_PAD_CIRCLE, 128u, 128u, MG_MFD_X + 40, MG_MFD_Y + 30, false, false);
    ts += 240u;
    mg_step_sample(&sys, ts, PORT_PAD_CIRCLE, 128u, 128u, MG_MFD_X + 40, MG_MFD_Y + 30, false, false);
    ts += 20u;
    mg_step_sample(&sys, ts, 0u, 128u, 128u, MG_MFD_X + 40, MG_MFD_Y + 30, false, false);
    ts += 20u;
    mg_step_sample(&sys, ts, 0u, 128u, 128u, MG_MFD_X + 40, MG_MFD_Y + 30, false, false);
    bool hold_no_stop = (sys.mode == PORT_MG_MODE_PONG && sys.circle_stops == 0u);

    // 3. Test GamesMenu box (1,1)-(6,6) transition in MFD
    ts += 20u;
    mg_step_sample(&sys, ts, PORT_PAD_CROSS, 128u, 128u, MG_MFD_X + 3, MG_MFD_Y + 3, true, false);
    ts += 20u;
    mg_step_sample(&sys, ts, PORT_PAD_CROSS, 128u, 128u, MG_MFD_X + 3, MG_MFD_Y + 3, false, false);
    ts += 20u;
    mg_step_sample(&sys, ts, 0u, 128u, 128u, MG_MFD_X + 3, MG_MFD_Y + 3, false, false);
    ts += 20u;
    mg_step_sample(&sys, ts, 0u, 128u, 128u, MG_MFD_X + 3, MG_MFD_Y + 3, false, false);
    bool menu_box_ok = (sys.mode == PORT_MG_MODE_MENU && sys.gamesmenu_stops == 1u);

    // 4. Start Missile Command (MCOM): Cross fires left launcher (unmodified), Triangle fires right launcher (modified)
    ts += 20u;
    mg_start_mode(&sys, PORT_MG_MODE_MCOM, ts);
    // Cross press + release at (MG_MFD_X + 20, MG_MFD_Y + 20)
    ts += 20u;
    mg_step_sample(&sys, ts, PORT_PAD_CROSS, 128u, 128u, MG_MFD_X + 20, MG_MFD_Y + 20, true, false);
    ts += 20u;
    mg_step_sample(&sys, ts, PORT_PAD_CROSS, 128u, 128u, MG_MFD_X + 20, MG_MFD_Y + 20, false, false);
    ts += 20u;
    mg_step_sample(&sys, ts, 0u, 128u, 128u, MG_MFD_X + 20, MG_MFD_Y + 20, false, false);
    ts += 20u;
    mg_step_sample(&sys, ts, 0u, 128u, 128u, MG_MFD_X + 20, MG_MFD_Y + 20, false, false);

    // Triangle + Cross press + release at (MG_MFD_X + 54, MG_MFD_Y + 18) -> modified click!
    ts += 20u;
    mg_step_sample(&sys, ts, PORT_PAD_TRIANGLE | PORT_PAD_CROSS, 128u, 128u, MG_MFD_X + 54,
                   MG_MFD_Y + 18, true, false);
    ts += 20u;
    mg_step_sample(&sys, ts, PORT_PAD_TRIANGLE | PORT_PAD_CROSS, 128u, 128u, MG_MFD_X + 54,
                   MG_MFD_Y + 18, false, false);
    ts += 20u;
    mg_step_sample(&sys, ts, 0u, 128u, 128u, MG_MFD_X + 54, MG_MFD_Y + 18, false, false);
    ts += 20u;
    mg_step_sample(&sys, ts, 0u, 128u, 128u, MG_MFD_X + 54, MG_MFD_Y + 18, false, false);

    bool mcom_ok = (sys.mcom.left_shots == 1u && sys.mcom.right_shots == 1u &&
                    sys.mcom.lmissiles == 29u && sys.mcom.rmissiles == 29u &&
                    sys.unmod_clicks == 1u && sys.mod_clicks == 1u);

    // 5. Circle short tap (<200ms) stops MCOM cleanly ONCE, then 2nd Circle tap in MENU must not leak stop or pop MFD!
    for (int c = 0; c < 2; c++) {
        ts += 20u;
        mg_step_sample(&sys, ts, PORT_PAD_CIRCLE, 128u, 128u, MG_MFD_X + 35, MG_MFD_Y + 25, true,
                       false);
        ts += 20u;
        mg_step_sample(&sys, ts, PORT_PAD_CIRCLE, 128u, 128u, MG_MFD_X + 35, MG_MFD_Y + 25, false,
                       false);
        ts += 20u;
        mg_step_sample(&sys, ts, 0u, 128u, 128u, MG_MFD_X + 35, MG_MFD_Y + 25, false, false);
        ts += 20u;
        mg_step_sample(&sys, ts, 0u, 128u, 128u, MG_MFD_X + 35, MG_MFD_Y + 25, false, false);
    }

    bool stop_once_ok = (sys.mode == PORT_MG_MODE_MENU && !sys.in_minigame_owner &&
                         sys.circle_stops == 1u && sys.mfd_parent_pops == 0u &&
                         sys.pointer.depth == 2u &&
                         sys.pointer.stack[sys.pointer.depth - 1].id == PORT_PTR_OWNER_MFD);

    uint32_t pong_p = (uint32_t)sys.pong.p_pos;
    uint32_t pong_b = (uint32_t)sys.pong.bounces;
    uint32_t pong_sc = (uint32_t)(sys.pong.p_score + sys.pong.c_score);
    uint32_t crc = sys.trace_crc;

    port_present_shutdown();
    port_canvas_shutdown(&cnv);

    if (!pong_ok || !hold_no_stop || !menu_box_ok || !mcom_ok || !stop_once_ok || pres_crc == 0u) {
        snprintf(out_buf, out_cap,
                 "MG_ERR: pong=%d hold=%d box=%d mcom=%d stop=%d mode=%d own=%d d=%u cstop=%u "
                 "gbox=%u pops=%u l=%u r=%u crc=0x%08x pres=0x%08x\n",
                 (int)pong_ok, (int)hold_no_stop, (int)menu_box_ok, (int)mcom_ok,
                 (int)stop_once_ok, (int)sys.mode, (int)sys.in_minigame_owner,
                 (unsigned)sys.pointer.depth, (unsigned)sys.circle_stops,
                 (unsigned)sys.gamesmenu_stops, (unsigned)sys.mfd_parent_pops,
                 (unsigned)sys.mcom.left_shots, (unsigned)sys.mcom.right_shots, (unsigned)crc,
                 (unsigned)pres_crc);
        return -6;
    }

    int w = snprintf(
        out_buf, out_cap,
        "MG_PONG: ticks=%u pad=%u bounces=%u score=%u pres=0x%08x\n"
        "MG_CTRL: mod=%u/%u gbox=%u cstop=%u pops=%u rblk=%u crc=0x%08x\n",
        (unsigned)sys.pong_ticks, (unsigned)pong_p, (unsigned)pong_b, (unsigned)pong_sc,
        (unsigned)pres_crc, (unsigned)sys.unmod_clicks, (unsigned)sys.mod_clicks,
        (unsigned)sys.gamesmenu_stops, (unsigned)sys.circle_stops, (unsigned)sys.mfd_parent_pops,
        (unsigned)sys.right_conflicts_blocked, (unsigned)crc);
    if (w < 0 || (size_t)w >= out_cap) {
        return -7;
    }
    return 0;
}
