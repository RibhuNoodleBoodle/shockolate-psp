#include <pspctrl.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "lg_types.h"
#include "lg.h"
#include "2d.h"
#include "InitMac.h"
#include "Shock.h"
#include "game_screen.h"
#include "gr2ss.h"
#include "hkeyfunc.h"
#include "kb.h"
#include "loops.h"
#include "mouse.h"
#include "player.h"
#include "sdl_events.h"
#include "wares.h"

#include "port/pad.h"
#include "port/pointer.h"

extern int mlook_enabled;
extern short _current_loop;
extern uchar game_paused;
extern uchar full_game_3d;
extern struct fauxrend_context *svga_render_context;
extern uchar waiting_for_key;

extern void mouse_look_toggle(void);
extern void mouse_look_off(void);
extern uchar posture_hotkey_func(ushort keycode, uint32_t context, intptr_t data);
extern uchar hw_hotkey_callback(ushort keycode, uint32_t context, intptr_t data);
extern uchar cycle_weapons_func(ushort keycode, uint32_t context, intptr_t data);
extern void view3d_dclick(LGPoint pos, struct fauxrend_context *fr, bool shifted);
extern errtype uiShowMouse(LGRect *r);
extern errtype uiHideMouse(LGRect *r);

bool fullscreenActive = true;
uchar sshockKeyStates[256];

enum { kNumKBevents = 128, kNumMouseEvents = 128 };

static kbs_event kbEvents[kNumKBevents];
static int nextKBevent = 0;

static ss_mouse_event mouseEvents[kNumMouseEvents];
static int nextMouseEvent = 0;
ss_mouse_event latestMouseEvent;

static short MouseX = 160;
static short MouseY = 100;
static short MouseChaosX = 0;
static short MouseChaosY = 0;
static bool s_rel_mouse = false;
static bool s_cursor_shown = true;
static uint32_t s_mouse_btn_mask = 0;
static int s_rel_dx = 0;
static int s_rel_dy = 0;
static uint32_t s_prev_psp_btns = 0;

static PortPad s_pad;
static PortPointer s_ptr;
static bool s_input_ready = false;
static uint64_t s_gen_id = 1;
static int s_last_loop = -1;
static bool s_pause_menu_owner = false;
static int s_last_w = 0;
static int s_last_h = 0;
static bool s_gp_circle_chord = false;
static uint32_t s_nav_held_dir = 0;
static uint64_t s_nav_next_repeat_ms = 0;

#define PSP_DPAD_MASK (PORT_PAD_UP | PORT_PAD_DOWN | PORT_PAD_LEFT | PORT_PAD_RIGHT)

int pKbdStatusFlags = 0;
uchar btn_left = FALSE;
uchar btn_right = FALSE;

static void addKBevent(const kbs_event *ev) {
    if (nextKBevent < kNumKBevents) {
        kbEvents[nextKBevent++] = *ev;
    } else {
        memmove(&kbEvents[0], &kbEvents[1], sizeof(kbs_event) * (kNumKBevents - 1));
        kbEvents[kNumKBevents - 1] = *ev;
    }
}

static void addMouseEvent(const ss_mouse_event *ev) {
    latestMouseEvent = *ev;
    if (nextMouseEvent < kNumMouseEvents) {
        mouseEvents[nextMouseEvent++] = latestMouseEvent;
    } else {
        memmove(&mouseEvents[0], &mouseEvents[1], sizeof(ss_mouse_event) * (kNumMouseEvents - 1));
        mouseEvents[kNumMouseEvents - 1] = latestMouseEvent;
    }
}

static void SetMouseXY(int mx, int my) {
    int max_x = (gScreenWide > 1) ? (gScreenWide - 1) : 319;
    int max_y = (gScreenHigh > 1) ? (gScreenHigh - 1) : 199;
    if (mx < 0) mx = 0;
    if (mx > max_x) mx = max_x;
    if (my < 0) my = 0;
    if (my > max_y) my = max_y;
    MouseX = (short)mx;
    MouseY = (short)my;
}

static void emit_key(uchar code, uchar ascii, bool down, uchar modifiers) {
    kbs_event ev;
    ev.code = code;
    ev.state = down ? KBS_DOWN : KBS_UP;
    ev.ascii = ascii;
    ev.modifiers = modifiers;
    addKBevent(&ev);
    sshockKeyStates[code] = down ? (uchar)(KB_MOD_PRESSED | modifiers) : 0;
}

static void emit_mouse_ev(ushort type, int x, int y, uchar modifiers) {
    SetMouseXY(x, y);
    if (type == MOUSE_LDOWN) s_mouse_btn_mask |= SDL_BUTTON(SDL_BUTTON_LEFT);
    if (type == MOUSE_LUP) s_mouse_btn_mask &= ~SDL_BUTTON(SDL_BUTTON_LEFT);
    if (type == MOUSE_RDOWN) s_mouse_btn_mask |= SDL_BUTTON(SDL_BUTTON_RIGHT);
    if (type == MOUSE_RUP) s_mouse_btn_mask &= ~SDL_BUTTON(SDL_BUTTON_RIGHT);

    ss_mouse_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = type;
    ev.x = MouseX;
    ev.y = MouseY;
    ev.buttons = (uchar)(((s_mouse_btn_mask & SDL_BUTTON(SDL_BUTTON_LEFT)) ? (1 << MOUSE_LBUTTON) : 0) |
                         ((s_mouse_btn_mask & SDL_BUTTON(SDL_BUTTON_RIGHT)) ? (1 << MOUSE_RBUTTON) : 0));
    ev.timestamp = mouse_get_time();
    ev.modifiers = modifiers;
    addMouseEvent(&ev);
}

static uint32_t map_psp_buttons(uint32_t b) {
    uint32_t m = 0;
    if (b & PSP_CTRL_UP) m |= PORT_PAD_UP;
    if (b & PSP_CTRL_DOWN) m |= PORT_PAD_DOWN;
    if (b & PSP_CTRL_LEFT) m |= PORT_PAD_LEFT;
    if (b & PSP_CTRL_RIGHT) m |= PORT_PAD_RIGHT;
    if (b & PSP_CTRL_CROSS) m |= PORT_PAD_CROSS;
    if (b & PSP_CTRL_CIRCLE) m |= PORT_PAD_CIRCLE;
    if (b & PSP_CTRL_SQUARE) m |= PORT_PAD_SQUARE;
    if (b & PSP_CTRL_TRIANGLE) m |= PORT_PAD_TRIANGLE;
    if (b & PSP_CTRL_LTRIGGER) m |= PORT_PAD_L;
    if (b & PSP_CTRL_RTRIGGER) m |= PORT_PAD_R;
    if (b & PSP_CTRL_START) m |= PORT_PAD_START;
    if (b & PSP_CTRL_SELECT) m |= PORT_PAD_SELECT;
    return m;
}

static void get_gameplay_reticle(int *rx, int *ry) {
    if (full_game_3d) {
        *rx = gScreenWide > 0 ? gScreenWide / 2 : 160;
        *ry = gScreenHigh > 0 ? gScreenHigh / 2 : 100;
    } else {
        *rx = SCONV_X(SCREEN_VIEW_X + SCREEN_VIEW_WIDTH / 2);
        *ry = SCONV_Y(SCREEN_VIEW_Y + SCREEN_VIEW_HEIGHT / 2);
    }
}

static void clear_gameplay_holds(void) {
    sshockKeyStates[0x0D] = 0; // W
    sshockKeyStates[0x01] = 0; // S
    sshockKeyStates[0x00] = 0; // A
    sshockKeyStates[0x02] = 0; // D
    sshockKeyStates[0x31] = 0; // SPACE
    sshockKeyStates[0x7B] = 0; // LEFT
    sshockKeyStates[0x7C] = 0; // RIGHT
    sshockKeyStates[0x0C] = 0; // Q (lean left)
    sshockKeyStates[0x0E] = 0; // E (lean right)
    s_mouse_btn_mask = 0;
}

static void sync_pointer_context(uint64_t now_ms, PortPointerSink *sink) {
    int w = (gScreenWide > 0) ? gScreenWide : 320;
    int h = (gScreenHigh > 0) ? gScreenHigh : 200;
    if (w != s_last_w || h != s_last_h) {
        s_ptr.viewport.screen_w = PORT_PSP_SCREEN_W;
        s_ptr.viewport.screen_h = PORT_PSP_SCREEN_H;
        s_ptr.viewport.canvas_w = w;
        s_ptr.viewport.canvas_h = h;
        s_ptr.viewport.dst_x = 0;
        s_ptr.viewport.dst_y = 0;
        s_ptr.viewport.dst_w = PORT_PSP_SCREEN_W;
        s_ptr.viewport.dst_h = PORT_PSP_SCREEN_H;
        s_ptr.stack[0].x = w / 2;
        s_ptr.stack[0].y = h / 2;
        s_last_w = w;
        s_last_h = h;
    }

    if (_current_loop != s_last_loop) {
        clear_gameplay_holds();
        s_gp_circle_chord = false;
        s_nav_held_dir = 0;
        s_nav_next_repeat_ms = 0;
        s_pause_menu_owner = false;
        while (s_ptr.depth > 1) {
            port_pointer_pop_owner(&s_ptr, &s_pad, now_ms, sink);
        }
        if (_current_loop == SETUP_LOOP || _current_loop == AUTOMAP_LOOP) {
            port_pointer_push_owner(&s_ptr, &s_pad, PORT_PTR_OWNER_SETUP, PORT_CTX_UI, now_ms, sink);
            uiShowMouse(NULL);
        } else if (_current_loop == GAME_LOOP) {
            // HUD with menu & pointer mode
            if (mlook_enabled) {
                mouse_look_off();
            }
            port_pointer_push_owner(&s_ptr, &s_pad, PORT_PTR_OWNER_INVENTORY, PORT_CTX_UI, now_ms, sink);
            uiShowMouse(NULL);
        } else if (_current_loop == CUTSCENE_LOOP) {
            port_pointer_push_owner(&s_ptr, &s_pad, PORT_PTR_OWNER_SETUP, PORT_CTX_CUTSCENE, now_ms, sink);
        } else {
            // FULLSCREEN_LOOP / CYBER_LOOP -> Fullscreen gameplay mode
            uiHideMouse(NULL);
            port_pad_set_context(&s_pad, PORT_CTX_GAMEPLAY, now_ms, NULL, 0, NULL);
        }
        s_last_loop = _current_loop;
    }

    if (_current_loop == FULLSCREEN_LOOP || _current_loop == CYBER_LOOP) {
        if (game_paused && !s_pause_menu_owner) {
            clear_gameplay_holds();
            s_gp_circle_chord = false;
            s_nav_held_dir = 0;
            s_nav_next_repeat_ms = 0;
            s_pause_menu_owner = true;
            port_pointer_push_owner(&s_ptr, &s_pad, PORT_PTR_OWNER_DIALOG, PORT_CTX_UI, now_ms, sink);
            uiShowMouse(NULL);
        } else if (!game_paused && s_pause_menu_owner) {
            s_pause_menu_owner = false;
            s_nav_held_dir = 0;
            s_nav_next_repeat_ms = 0;
            port_pointer_pop_owner(&s_ptr, &s_pad, now_ms, sink);
            uiHideMouse(NULL);
        }
    }
}

static void init_psp_input(void) {
    if (s_input_ready) {
        return;
    }
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    PortPadConfig cfg = port_pad_default_config();
    cfg.debounce_ms = 0u;
    port_pad_init(&s_pad, &cfg);
    int w = (gScreenWide > 0) ? gScreenWide : 320;
    int h = (gScreenHigh > 0) ? gScreenHigh : 200;
    port_pointer_init(&s_ptr, w, h);
    s_ptr.viewport.dst_x = 0;
    s_ptr.viewport.dst_y = 0;
    s_ptr.viewport.dst_w = PORT_PSP_SCREEN_W;
    s_ptr.viewport.dst_h = PORT_PSP_SCREEN_H;
    s_last_w = w;
    s_last_h = h;
    s_input_ready = true;
}

static void emit_nav_dir_key(uint32_t dir, bool down) {
    switch (dir) {
    case PORT_PAD_UP:
        emit_key(0x7E, 0, down, 0);
        break;
    case PORT_PAD_DOWN:
        emit_key(0x7D, 0, down, 0);
        break;
    case PORT_PAD_LEFT:
        emit_key(0x7B, 0, down, 0);
        break;
    case PORT_PAD_RIGHT:
        emit_key(0x7C, 0, down, 0);
        break;
    default:
        break;
    }
}

void pump_events(void) {
    init_psp_input();

    uint64_t now_ms = (uint64_t)SDL_GetTicks();
    if (now_ms <= s_pad.last_step_ms) {
        now_ms = s_pad.last_step_ms + 1u;
    }

    SceCtrlData raw;
    SceCtrlLatch latch;
    memset(&raw, 0, sizeof(raw));
    memset(&latch, 0, sizeof(latch));
    if (sceCtrlPeekBufferPositive(&raw, 1) < 0) {
        return;
    }
    (void)sceCtrlReadLatch(&latch);

    uint32_t btns = map_psp_buttons(raw.Buttons);
    uint32_t latch_make = map_psp_buttons(latch.uiMake);
    uint32_t pressed_raw = btns & ~s_prev_psp_btns;
    uint32_t released_raw = s_prev_psp_btns & ~btns;
    // Recover ultra-short taps that opened and closed strictly between two video frames
    uint32_t quick_tap = latch_make & ~btns & ~s_prev_psp_btns;
    uint32_t any_pressed = pressed_raw | quick_tap;
    s_prev_psp_btns = btns;

    // Splash / Cutscene fast skip
    if ((waiting_for_key && any_pressed != 0) ||
        (_current_loop == CUTSCENE_LOOP &&
         (any_pressed & (PORT_PAD_CROSS | PORT_PAD_CIRCLE | PORT_PAD_SQUARE | PORT_PAD_START | PORT_PAD_SELECT)))) {
        emit_key(0x31, ' ', true, 0);
        emit_key(0x31, ' ', false, 0);
        return;
    }

    PortPointerSink sink;
    memset(&sink, 0, sizeof(sink));
    sink.auto_handle_right_tap = true; // Circle performs right-click in HUD/menus without exiting HUD mode
    sync_pointer_context(now_ms, &sink);

    // D-pad (and Circle in gameplay) are handled below without 200ms tap/hold cutoffs or 1-frame debounce lag
    uint32_t pad_btns = btns & ~PSP_DPAD_MASK;
    if (s_pad.context == PORT_CTX_GAMEPLAY) {
        pad_btns &= ~PORT_PAD_CIRCLE;
    }

    PortPadSample sample;
    sample.timestamp_ms = now_ms;
    sample.buttons = pad_btns;
    sample.lx = raw.Lx;
    sample.ly = raw.Ly;
    port_pad_push_sample(&s_pad, &sample);

    PortPadAction acts[32];
    size_t act_count = 0;
    s_gen_id++;
    port_pointer_pump_generation(&s_ptr, &s_pad, s_gen_id, now_ms, &sink, acts, 32, &act_count);

    // 1. Dispatch pointer events emitted by PortPointer (HUD + MFDs + Inventory + Menus)
    for (size_t i = 0; i < sink.count; i++) {
        PortPointerEvent *pe = &sink.events[i];
        switch (pe->type) {
        case PORT_PTR_EV_MOVE:
            emit_mouse_ev(MOUSE_MOTION, pe->x, pe->y, 0);
            break;
        case PORT_PTR_EV_LEFT_DOWN:
            emit_mouse_ev(MOUSE_LDOWN, pe->x, pe->y, 0);
            break;
        case PORT_PTR_EV_LEFT_UP:
            emit_mouse_ev(MOUSE_LUP, pe->x, pe->y, 0);
            break;
        case PORT_PTR_EV_MOD_LEFT_DOWN:
            emit_mouse_ev(MOUSE_LDOWN, pe->x, pe->y, KB_MOD_SHIFT);
            break;
        case PORT_PTR_EV_MOD_LEFT_UP:
            emit_mouse_ev(MOUSE_LUP, pe->x, pe->y, KB_MOD_SHIFT);
            break;
        case PORT_PTR_EV_RIGHT_DOWN:
            emit_mouse_ev(MOUSE_RDOWN, pe->x, pe->y, 0);
            break;
        case PORT_PTR_EV_RIGHT_UP:
            emit_mouse_ev(MOUSE_RUP, pe->x, pe->y, 0);
            break;
        case PORT_PTR_EV_SCROLL_UP:
            emit_mouse_ev(MOUSE_WHEELUP, pe->x, pe->y, 0);
            break;
        case PORT_PTR_EV_SCROLL_DOWN:
            emit_mouse_ev(MOUSE_WHEELDN, pe->x, pe->y, 0);
            break;
        case PORT_PTR_EV_MINIGAME_STOP:
        case PORT_PTR_EV_CANCEL_UNHANDLED:
            emit_key(0x35, 27, true, 0);
            emit_key(0x35, 27, false, 0);
            break;
        default:
            break;
        }
    }

    // 2. Consistent D-pad (plus gameplay Circle) handling across menus, HUD, and fullscreen
    uint32_t dp_pressed = any_pressed & PSP_DPAD_MASK;
    if ((btns & (PORT_PAD_UP | PORT_PAD_DOWN)) == (PORT_PAD_UP | PORT_PAD_DOWN)) {
        dp_pressed &= ~(PORT_PAD_UP | PORT_PAD_DOWN);
    }
    if ((btns & (PORT_PAD_LEFT | PORT_PAD_RIGHT)) == (PORT_PAD_LEFT | PORT_PAD_RIGHT)) {
        dp_pressed &= ~(PORT_PAD_LEFT | PORT_PAD_RIGHT);
    }

    if (_current_loop == SETUP_LOOP || _current_loop == AUTOMAP_LOOP || game_paused) {
        static const uint32_t dirs[4] = {PORT_PAD_UP, PORT_PAD_DOWN, PORT_PAD_LEFT, PORT_PAD_RIGHT};
        for (int d = 0; d < 4; d++) {
            uint32_t bit = dirs[d];
            if (dp_pressed & bit) {
                emit_nav_dir_key(bit, true);
                if (btns & bit) {
                    s_nav_held_dir = bit;
                    s_nav_next_repeat_ms = now_ms + 320u;
                } else {
                    emit_nav_dir_key(bit, false);
                }
            } else if (released_raw & bit) {
                emit_nav_dir_key(bit, false);
                if (s_nav_held_dir == bit) {
                    s_nav_held_dir = 0;
                    s_nav_next_repeat_ms = 0;
                }
            }
        }
        if (s_nav_held_dir != 0 && (btns & s_nav_held_dir) != 0 && now_ms >= s_nav_next_repeat_ms) {
            emit_nav_dir_key(s_nav_held_dir, true);
            emit_nav_dir_key(s_nav_held_dir, false);
            s_nav_next_repeat_ms = now_ms + 90u;
        }
    } else if (_current_loop == FULLSCREEN_LOOP || _current_loop == CYBER_LOOP || _current_loop == GAME_LOOP) {
        s_nav_held_dir = 0;
        s_nav_next_repeat_ms = 0;

        bool gameplay_circle = (_current_loop != GAME_LOOP) && ((btns & PORT_PAD_CIRCLE) != 0);
        if (gameplay_circle) {
            if (((btns & PSP_DPAD_MASK) | dp_pressed) != 0) {
                s_gp_circle_chord = true;
            }
            if (dp_pressed & PORT_PAD_UP) {
                int p = player_struct.posture - 1;
                if (p >= 0) posture_hotkey_func(0, 0, p);
            }
            if (dp_pressed & PORT_PAD_DOWN) {
                int p = player_struct.posture + 1;
                if (p <= 2) posture_hotkey_func(0, 0, p);
            }
            sshockKeyStates[0x0C] = ((btns & PORT_PAD_LEFT) && !(btns & PORT_PAD_RIGHT)) ? KB_MOD_PRESSED : 0;
            sshockKeyStates[0x0E] = ((btns & PORT_PAD_RIGHT) && !(btns & PORT_PAD_LEFT)) ? KB_MOD_PRESSED : 0;
        } else {
            sshockKeyStates[0x0C] = 0;
            sshockKeyStates[0x0E] = 0;

            if (dp_pressed & PORT_PAD_UP) {
                hw_hotkey_callback(0, 0, HARDWARE_LANTERN);
            }
            if (dp_pressed & PORT_PAD_DOWN) {
                if (_current_loop == FULLSCREEN_LOOP || _current_loop == CYBER_LOOP) {
                    mouse_look_toggle();
                } else {
                    int p = (player_struct.posture == 0) ? 1 : 0;
                    posture_hotkey_func(0, 0, p);
                }
            }
            if (dp_pressed & PORT_PAD_LEFT) {
                cycle_weapons_func(0, 0, -1);
            }
            if (dp_pressed & PORT_PAD_RIGHT) {
                cycle_weapons_func(0, 0, 1);
            }
        }

        if (_current_loop != GAME_LOOP &&
            ((released_raw & PORT_PAD_CIRCLE) || (quick_tap & PORT_PAD_CIRCLE))) {
            sshockKeyStates[0x0C] = 0;
            sshockKeyStates[0x0E] = 0;
            if (!s_gp_circle_chord) {
                emit_key(0x35, 27, true, 0);
                emit_key(0x35, 27, false, 0);
            }
            s_gp_circle_chord = false;
        }
    }

    // 3. Dispatch PortPad mode/gameplay actions
    for (size_t i = 0; i < act_count; i++) {
        PortPadAction a = acts[i];
        switch (a.type) {
        case PORT_ACT_CANCEL_ALL:
            clear_gameplay_holds();
            break;
        case PORT_ACT_CUTSCENE_SKIP:
            emit_key(0x31, ' ', true, 0);
            emit_key(0x31, ' ', false, 0);
            break;
        case PORT_ACT_OPEN_INVENTORY:
            // In FULLSCREEN_LOOP -> switch to HUD with menu & pointer mode (GAME_LOOP)
            if (_current_loop == FULLSCREEN_LOOP) {
                change_mode_func(0, 0, GAME_LOOP);
            }
            break;
        case PORT_ACT_CLOSE_INVENTORY:
            // In SETUP_LOOP -> confirm Enter; in GAME_LOOP -> switch to Fullscreen Gameplay mode (unless paused)
            if (_current_loop == SETUP_LOOP) {
                emit_key(0x24, '\r', true, 0);
                emit_key(0x24, '\r', false, 0);
            } else if (_current_loop == GAME_LOOP && !game_paused) {
                change_mode_func(0, 0, FULLSCREEN_LOOP);
            }
            break;
        case PORT_ACT_MAIN_MENU:
            clear_gameplay_holds();
            emit_key(0x35, 27, true, 0);
            emit_key(0x35, 27, false, 0);
            break;
        case PORT_ACT_JUMP:
            emit_key(0x31, ' ', true, 0);
            break;
        case PORT_ACT_TURN_LEFT_DOWN:
            sshockKeyStates[0x7B] = KB_MOD_PRESSED;
            break;
        case PORT_ACT_TURN_LEFT_UP:
            sshockKeyStates[0x7B] = 0;
            break;
        case PORT_ACT_TURN_RIGHT_DOWN:
            sshockKeyStates[0x7C] = KB_MOD_PRESSED;
            break;
        case PORT_ACT_TURN_RIGHT_UP:
            sshockKeyStates[0x7C] = 0;
            break;
        case PORT_ACT_LEAN_LEFT_DOWN:
            sshockKeyStates[0x0C] = KB_MOD_PRESSED;
            break;
        case PORT_ACT_LEAN_LEFT_UP:
            sshockKeyStates[0x0C] = 0;
            break;
        case PORT_ACT_LEAN_RIGHT_DOWN:
            sshockKeyStates[0x0E] = KB_MOD_PRESSED;
            break;
        case PORT_ACT_LEAN_RIGHT_UP:
            sshockKeyStates[0x0E] = 0;
            break;
        case PORT_ACT_STANCE_LOWER: {
            int p = player_struct.posture + 1;
            if (p <= 2) posture_hotkey_func(0, 0, p);
            break;
        }
        case PORT_ACT_STANCE_HIGHER: {
            int p = player_struct.posture - 1;
            if (p >= 0) posture_hotkey_func(0, 0, p);
            break;
        }
        case PORT_ACT_TOGGLE_MOUSELOOK:
            mouse_look_toggle();
            break;
        case PORT_ACT_TOGGLE_FLASHLIGHT:
            hw_hotkey_callback(0, 0, HARDWARE_LANTERN);
            break;
        case PORT_ACT_WEAPON_PREV:
            cycle_weapons_func(0, 0, -1);
            break;
        case PORT_ACT_WEAPON_NEXT:
            cycle_weapons_func(0, 0, 1);
            break;
        case PORT_ACT_ATTACK_DOWN: {
            int rx, ry;
            get_gameplay_reticle(&rx, &ry);
            emit_mouse_ev(MOUSE_MOTION, rx, ry, 0);
            emit_mouse_ev(MOUSE_RDOWN, rx, ry, 0);
            break;
        }
        case PORT_ACT_ATTACK_UP: {
            int rx, ry;
            get_gameplay_reticle(&rx, &ry);
            emit_mouse_ev(MOUSE_RUP, rx, ry, 0);
            break;
        }
        case PORT_ACT_USE_ONCE: {
            LGPoint pos;
            int rx, ry;
            get_gameplay_reticle(&rx, &ry);
            pos.x = (short)rx;
            pos.y = (short)ry;
            if (svga_render_context != NULL) {
                view3d_dclick(pos, svga_render_context, false);
            }
            break;
        }
        case PORT_ACT_REJECT_OVERLAY:
            emit_key(0x35, 27, true, 0);
            emit_key(0x35, 27, false, 0);
            break;
        default:
            break;
        }
    }

    if (released_raw & PORT_PAD_CROSS) {
        sshockKeyStates[0x31] = 0;
    }

    // 4. Analog nub in PORT_CTX_GAMEPLAY (Fullscreen & Cyberspace):
    //    - Mouselook OFF: walk/strafe (W/S/A/D), full forward push runs (W+Shift)
    //    - Mouselook ON: relative yaw/pitch look via mouselook.c
    if (s_pad.context == PORT_CTX_GAMEPLAY && !game_paused) {
        if (mlook_enabled) {
            sshockKeyStates[0x0D] = 0;
            sshockKeyStates[0x01] = 0;
            sshockKeyStates[0x00] = 0;
            sshockKeyStates[0x02] = 0;
            if (s_pad.nub_active) {
                s_rel_dx += (int)roundf(s_pad.nub_x * 6.0f);
                s_rel_dy += (int)roundf(s_pad.nub_y * 5.0f);
            }
        } else {
            if (s_pad.nub_active) {
                sshockKeyStates[0x0D] = (s_pad.nub_y < -0.20f)
                                            ? (uchar)(KB_MOD_PRESSED | (s_pad.nub_y < -0.80f ? KB_MOD_SHIFT : 0))
                                            : 0;
                sshockKeyStates[0x01] = (s_pad.nub_y > 0.20f) ? KB_MOD_PRESSED : 0;
                sshockKeyStates[0x00] = (s_pad.nub_x < -0.20f) ? KB_MOD_PRESSED : 0;
                sshockKeyStates[0x02] = (s_pad.nub_x > 0.20f) ? KB_MOD_PRESSED : 0;
            } else {
                sshockKeyStates[0x0D] = 0;
                sshockKeyStates[0x01] = 0;
                sshockKeyStates[0x00] = 0;
                sshockKeyStates[0x02] = 0;
            }
        }
    }
}

int kb_startup(void *v) {
    (void)v;
    pKbdStatusFlags = 0;
    memset(sshockKeyStates, 0, sizeof(sshockKeyStates));
    nextKBevent = 0;
    return 0;
}

int kb_shutdown(void) { return 0; }
int kb_get_flags(void) { return pKbdStatusFlags; }
void kb_set_flags(int flags) { pKbdStatusFlags = flags; }

kbs_event kb_look_next(void) {
    kbs_event retEvent = {0xFF, 0x00, 0, 0};
    if ((pKbdStatusFlags & KBF_BLOCK) && nextKBevent == 0) {
        while (nextKBevent == 0) {
            pump_events();
            SDL_Delay(16);
        }
    }
    if (nextKBevent > 0) {
        retEvent = kbEvents[0];
    }
    return retEvent;
}

kbs_event kb_next(void) {
    kbs_event retEvent = kb_look_next();
    if (nextKBevent > 0) {
        --nextKBevent;
        memmove(&kbEvents[0], &kbEvents[1], sizeof(kbs_event) * (kNumKBevents - 1));
    }
    return retEvent;
}

void kb_flush(void) { nextKBevent = 0; }

uchar kb_state(uchar code) { return sshockKeyStates[code] != 0; }

errtype mouse_next(ss_mouse_event *res) {
    if (nextMouseEvent <= 0) {
        return ERR_DUNDERFLOW;
    }
    *res = mouseEvents[0];
    --nextMouseEvent;
    memmove(&mouseEvents[0], &mouseEvents[1], sizeof(ss_mouse_event) * (kNumMouseEvents - 1));
    return OK;
}

errtype mouse_flush(void) {
    nextMouseEvent = 0;
    return OK;
}

errtype mouse_get_xy(short *x, short *y) {
    *x = MouseX;
    *y = MouseY;
    return OK;
}

errtype mouse_put_xy(short x, short y) {
    SetMouseXY(x, y);
    return OK;
}

void middleize_mouse(void) {
    MouseX = latestMouseEvent.x = (short)(gScreenWide / 2);
    MouseY = latestMouseEvent.y = (short)(gScreenHigh / 2);
}

void get_mouselook_vel(int *vx, int *vy) {
    if (!mlook_enabled && s_cursor_shown) {
        *vx = 0;
        *vy = 0;
    } else {
        *vx = s_rel_dx + MouseChaosX;
        *vy = s_rel_dy + MouseChaosY;
        s_rel_dx = 0;
        s_rel_dy = 0;
        MouseChaosX = 0;
        MouseChaosY = 0;
    }
}

void set_mouse_chaos(short dx, short dy) {
    MouseChaosX = dx;
    MouseChaosY = dy;
}

void sdl_mouse_init(void) { nextMouseEvent = 0; }

Uint32 SDL_GetMouseState(int *x, int *y) {
    if (x) *x = MouseX;
    if (y) *y = MouseY;
    return s_mouse_btn_mask;
}

Uint32 SDL_GetRelativeMouseState(int *x, int *y) {
    if (x) *x = s_rel_dx;
    if (y) *y = s_rel_dy;
    s_rel_dx = 0;
    s_rel_dy = 0;
    return s_mouse_btn_mask;
}

int SDL_SetRelativeMouseMode(SDL_bool enabled) {
    s_rel_mouse = (enabled == SDL_TRUE);
    s_rel_dx = 0;
    s_rel_dy = 0;
    return 0;
}

int SDL_ShowCursor(int toggle) {
    if (toggle == SDL_ENABLE) {
        s_cursor_shown = true;
    } else if (toggle == SDL_DISABLE) {
        s_cursor_shown = false;
    }
    return s_cursor_shown ? SDL_ENABLE : SDL_DISABLE;
}

void SDL_GetWindowSize(SDL_Window *w, int *out_w, int *out_h) {
    (void)w;
    if (out_w) *out_w = gScreenWide > 0 ? gScreenWide : 320;
    if (out_h) *out_h = gScreenHigh > 0 ? gScreenHigh : 200;
}

void SDL_WarpMouseInWindow(SDL_Window *w, int x, int y) {
    (void)w;
    SetMouseXY(x, y);
}

int SDL_RenderGetLogicalSize(SDL_Renderer *r, int *out_w, int *out_h) {
    (void)r;
    if (out_w) *out_w = gScreenWide > 0 ? gScreenWide : 320;
    if (out_h) *out_h = gScreenHigh > 0 ? gScreenHigh : 200;
    return 0;
}

SDL_Keymod SDL_GetModState(void) { return KMOD_NONE; }
