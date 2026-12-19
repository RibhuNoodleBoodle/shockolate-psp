#include "port/pad.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define NUM_PAD_BUTTONS 12

enum {
    BIT_UP = 0,
    BIT_DOWN = 1,
    BIT_LEFT = 2,
    BIT_RIGHT = 3,
    BIT_CROSS = 4,
    BIT_CIRCLE = 5,
    BIT_SQUARE = 6,
    BIT_TRIANGLE = 7,
    BIT_L = 8,
    BIT_R = 9,
    BIT_START = 10,
    BIT_SELECT = 11
};

static void emit_action(PortPadAction *out_actions, size_t max_actions, size_t *out_count,
                        uint64_t ts, PortPadActionType type) {
    if (type == PORT_ACT_NONE || out_count == NULL) {
        return;
    }
    if (out_actions != NULL && *out_count < max_actions) {
        out_actions[*out_count].timestamp_ms = ts;
        out_actions[*out_count].type = type;
    }
    (*out_count)++;
}

static bool is_dpad_ambiguous(uint32_t dpad_mask) {
    bool ud = (dpad_mask & (PORT_PAD_UP | PORT_PAD_DOWN)) != 0;
    bool lr = (dpad_mask & (PORT_PAD_LEFT | PORT_PAD_RIGHT)) != 0;
    bool both_ud = (dpad_mask & (PORT_PAD_UP | PORT_PAD_DOWN)) == (PORT_PAD_UP | PORT_PAD_DOWN);
    bool both_lr = (dpad_mask & (PORT_PAD_LEFT | PORT_PAD_RIGHT)) == (PORT_PAD_LEFT | PORT_PAD_RIGHT);
    return (ud && lr) || both_ud || both_lr;
}

static void release_active_holds(PortPad *pad, uint64_t ts, PortPadAction *out_actions,
                                 size_t max_actions, size_t *out_count) {
    if (pad->attack_held) {
        pad->attack_held = false;
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_ATTACK_UP);
    }
    if (pad->turn_left_held) {
        pad->turn_left_held = false;
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_TURN_LEFT_UP);
    }
    if (pad->turn_right_held) {
        pad->turn_right_held = false;
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_TURN_RIGHT_UP);
    }
    if (pad->lean_left_held) {
        pad->lean_left_held = false;
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_LEAN_LEFT_UP);
    }
    if (pad->lean_right_held) {
        pad->lean_right_held = false;
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_LEAN_RIGHT_UP);
    }
    if (pad->ui_left_held) {
        pad->ui_left_held = false;
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_LEFT_UP);
    }
    if (pad->ui_left_mod_held) {
        pad->ui_left_mod_held = false;
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_MOD_LEFT_UP);
    }
    if (pad->ui_right_held) {
        pad->ui_right_held = false;
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_RIGHT_UP);
    }
    pad->scroll_dir = 0;
    pad->scroll_next_ms = 0;
}

static void clear_chord_and_pending(PortPad *pad) {
    pad->circle_chord_reserved = false;
    pad->circle_hold_qualified = false;
    pad->dpad_chord_suppressed = false;
    pad->dpad_pending_dir = 0;
    pad->dpad_pending_ms = 0;
    pad->buffered_stance_dir = 0;
}

PortPadConfig port_pad_default_config(void) {
    PortPadConfig cfg;
    cfg.debounce_ms = 12u;
    cfg.tap_max_ms = 200u;
    cfg.boost_delay_ms = 400u;
    cfg.scroll_initial_ms = 400u;
    cfg.scroll_repeat_ms = 100u;
    cfg.deadzone_enter = 0.18f;
    cfg.deadzone_exit = 0.14f;
    cfg.boost_threshold = 0.80f;
    return cfg;
}

int port_pad_init(PortPad *pad, const PortPadConfig *cfg) {
    if (pad == NULL) {
        return -1;
    }
    memset(pad, 0, sizeof(*pad));
    pad->cfg = (cfg != NULL) ? *cfg : port_pad_default_config();
    if (pad->cfg.tap_max_ms == 0 || pad->cfg.deadzone_enter <= pad->cfg.deadzone_exit ||
        pad->cfg.deadzone_enter >= 1.0f || pad->cfg.deadzone_exit < 0.0f) {
        memset(pad, 0, sizeof(*pad));
        return -2;
    }
    pad->context = PORT_CTX_GAMEPLAY;
    pad->initialized = true;
    return 0;
}

void port_pad_reset(PortPad *pad) {
    if (pad == NULL || !pad->initialized) {
        return;
    }
    PortPadConfig saved_cfg = pad->cfg;
    memset(pad, 0, sizeof(*pad));
    pad->cfg = saved_cfg;
    pad->context = PORT_CTX_GAMEPLAY;
    pad->initialized = true;
}

int port_pad_push_sample(PortPad *pad, const PortPadSample *sample) {
    if (pad == NULL || !pad->initialized || sample == NULL) {
        return -1;
    }
    if (pad->has_last_sample_ts && sample->timestamp_ms <= pad->last_sample_ts) {
        // Ignore duplicate or backwards timestamps.
        return 1;
    }
    if (pad->q_count >= PORT_PAD_QUEUE_CAP) {
        // Ring overflow: cancel safely and require neutral before accepting new actions.
        pad->q_head = 0;
        pad->q_tail = 0;
        pad->q_count = 0;
        pad->overflow_latched = true;
        pad->has_last_sample_ts = true;
        pad->last_sample_ts = sample->timestamp_ms;
        return -2;
    }

    pad->queue[pad->q_tail] = *sample;
    pad->q_tail = (pad->q_tail + 1) % PORT_PAD_QUEUE_CAP;
    pad->q_count++;
    pad->has_last_sample_ts = true;
    pad->last_sample_ts = sample->timestamp_ms;
    return 0;
}

void port_pad_normalize_nub(PortPad *pad, uint8_t lx, uint8_t ly, uint64_t timestamp_ms) {
    if (pad == NULL || !pad->initialized) {
        return;
    }
    float nx = ((float)lx - 128.0f) / 127.0f;
    float ny = ((float)ly - 128.0f) / 127.0f;
    if (nx < -1.0f) nx = -1.0f;
    if (nx > 1.0f) nx = 1.0f;
    if (ny < -1.0f) ny = -1.0f;
    if (ny > 1.0f) ny = 1.0f;

    float r = sqrtf(nx * nx + ny * ny);
    if (pad->nub_require_neutral) {
        if (r <= pad->cfg.deadzone_exit) {
            pad->nub_require_neutral = false;
        }
        pad->nub_active = false;
        pad->nub_x = 0.0f;
        pad->nub_y = 0.0f;
        pad->nub_mag = 0.0f;
        pad->boost_active = false;
        pad->boost_start_ms = 0;
        return;
    }

    float thresh = pad->nub_active ? pad->cfg.deadzone_exit : pad->cfg.deadzone_enter;
    if (r < thresh || r < 1e-6f) {
        pad->nub_active = false;
        pad->nub_x = 0.0f;
        pad->nub_y = 0.0f;
        pad->nub_mag = 0.0f;
        pad->boost_active = false;
        pad->boost_start_ms = 0;
        return;
    }

    float clamped_r = (r > 1.0f) ? 1.0f : r;
    float scaled = (clamped_r - pad->cfg.deadzone_enter) / (1.0f - pad->cfg.deadzone_enter);
    if (scaled < 0.0f) scaled = 0.0f;
    if (scaled > 1.0f) scaled = 1.0f;

    pad->nub_active = true;
    pad->nub_x = (nx / r) * scaled;
    pad->nub_y = (ny / r) * scaled;
    pad->nub_mag = scaled;

    if (scaled >= pad->cfg.boost_threshold) {
        if (pad->boost_start_ms == 0) {
            pad->boost_start_ms = timestamp_ms;
        }
        if ((timestamp_ms - pad->boost_start_ms) >= pad->cfg.boost_delay_ms) {
            pad->boost_active = true;
        }
    } else {
        pad->boost_start_ms = 0;
        pad->boost_active = false;
    }
}

int port_pad_set_context(PortPad *pad, PortPadContext new_ctx, uint64_t timestamp_ms,
                         PortPadAction *out_actions, size_t max_actions, size_t *out_count) {
    if (pad == NULL || !pad->initialized || out_count == NULL) {
        return -1;
    }
    *out_count = 0;
    if (pad->context == new_ctx) {
        return 0;
    }

    release_active_holds(pad, timestamp_ms, out_actions, max_actions, out_count);
    clear_chord_and_pending(pad);

    // Suppress any currently held buttons until released, and require nub recenter.
    uint32_t held_mask = 0;
    for (int i = 0; i < NUM_PAD_BUTTONS; i++) {
        if (pad->btns[i].stable_down || pad->btns[i].raw_down) {
            held_mask |= (1u << i);
            pad->btns[i].suppressed = true;
        }
    }
    pad->suppress_mask = held_mask;
    pad->nub_require_neutral = pad->nub_active;
    pad->nub_active = false;
    pad->nub_x = 0.0f;
    pad->nub_y = 0.0f;
    pad->nub_mag = 0.0f;
    pad->boost_active = false;
    pad->boost_start_ms = 0;

    pad->context = new_ctx;
    emit_action(out_actions, max_actions, out_count, timestamp_ms, PORT_ACT_CANCEL_ALL);
    return 0;
}

static uint32_t stable_mask(const PortPad *pad) {
    uint32_t m = 0;
    for (int i = 0; i < NUM_PAD_BUTTONS; i++) {
        if (pad->btns[i].stable_down && !pad->btns[i].suppressed) {
            m |= (1u << i);
        }
    }
    return m;
}

static void advance_deadlines(PortPad *pad, uint64_t now_ms, PortPadAction *out_actions,
                              size_t max_actions, size_t *out_count) {
    uint32_t cur = stable_mask(pad);

    if (pad->context == PORT_CTX_GAMEPLAY) {
        // Circle hold qualification (>= 200 ms)
        if ((cur & PORT_PAD_CIRCLE) != 0 && !pad->btns[BIT_CIRCLE].hold_fired) {
            if ((now_ms - pad->btns[BIT_CIRCLE].stable_onset_ms) >= pad->cfg.tap_max_ms) {
                uint64_t t_qual = pad->btns[BIT_CIRCLE].stable_onset_ms + pad->cfg.tap_max_ms;
                pad->btns[BIT_CIRCLE].hold_fired = true;
                pad->circle_hold_qualified = true;

                // Drain buffered short stance tap if any
                if (pad->buffered_stance_dir == PORT_PAD_DOWN) {
                    emit_action(out_actions, max_actions, out_count, t_qual, PORT_ACT_STANCE_LOWER);
                    pad->buffered_stance_dir = 0;
                } else if (pad->buffered_stance_dir == PORT_PAD_UP) {
                    emit_action(out_actions, max_actions, out_count, t_qual, PORT_ACT_STANCE_HIGHER);
                    pad->buffered_stance_dir = 0;
                }
            }
        }

        // Circle + Left/Right lean hold qualification (both held >= 200 ms)
        if (pad->circle_chord_reserved && pad->circle_hold_qualified && !pad->dpad_chord_suppressed) {
            if ((cur & PORT_PAD_LEFT) != 0 && !pad->lean_left_held &&
                (now_ms - pad->btns[BIT_LEFT].stable_onset_ms) >= pad->cfg.tap_max_ms) {
                uint64_t t_lean = pad->btns[BIT_LEFT].stable_onset_ms + pad->cfg.tap_max_ms;
                if (pad->btns[BIT_CIRCLE].stable_onset_ms + pad->cfg.tap_max_ms > t_lean) {
                    t_lean = pad->btns[BIT_CIRCLE].stable_onset_ms + pad->cfg.tap_max_ms;
                }
                pad->lean_left_held = true;
                pad->btns[BIT_LEFT].hold_fired = true;
                emit_action(out_actions, max_actions, out_count, t_lean, PORT_ACT_LEAN_LEFT_DOWN);
            }
            if ((cur & PORT_PAD_RIGHT) != 0 && !pad->lean_right_held &&
                (now_ms - pad->btns[BIT_RIGHT].stable_onset_ms) >= pad->cfg.tap_max_ms) {
                uint64_t t_lean = pad->btns[BIT_RIGHT].stable_onset_ms + pad->cfg.tap_max_ms;
                if (pad->btns[BIT_CIRCLE].stable_onset_ms + pad->cfg.tap_max_ms > t_lean) {
                    t_lean = pad->btns[BIT_CIRCLE].stable_onset_ms + pad->cfg.tap_max_ms;
                }
                pad->lean_right_held = true;
                pad->btns[BIT_RIGHT].hold_fired = true;
                emit_action(out_actions, max_actions, out_count, t_lean, PORT_ACT_LEAN_RIGHT_DOWN);
            }
        }

        // Plain Right hold (>= 200 ms) -> single-shot weapon next (no repeat)
        if (!pad->circle_chord_reserved && !pad->dpad_chord_suppressed &&
            (cur & PORT_PAD_RIGHT) != 0 && !pad->btns[BIT_RIGHT].hold_fired &&
            !is_dpad_ambiguous(cur & (PORT_PAD_UP | PORT_PAD_DOWN | PORT_PAD_LEFT | PORT_PAD_RIGHT))) {
            if ((now_ms - pad->btns[BIT_RIGHT].stable_onset_ms) >= pad->cfg.tap_max_ms) {
                uint64_t t_hold = pad->btns[BIT_RIGHT].stable_onset_ms + pad->cfg.tap_max_ms;
                pad->btns[BIT_RIGHT].hold_fired = true;
                pad->dpad_pending_dir = 0;
                emit_action(out_actions, max_actions, out_count, t_hold, PORT_ACT_WEAPON_NEXT);
            }
        }
    } else if (pad->context == PORT_CTX_UI) {
        // Scroll repeat when L/R held
        if (pad->scroll_dir != 0 && pad->scroll_next_ms > 0 && now_ms >= pad->scroll_next_ms) {
            uint64_t t_rep = pad->scroll_next_ms;
            pad->scroll_next_ms += pad->cfg.scroll_repeat_ms;
            emit_action(out_actions, max_actions, out_count, t_rep,
                        (pad->scroll_dir < 0) ? PORT_ACT_SCROLL_UP : PORT_ACT_SCROLL_DOWN);
        }
    }
}

static void handle_debounced_edges(PortPad *pad, uint32_t prev_mask, uint32_t new_mask, uint64_t ts,
                                   PortPadAction *out_actions, size_t max_actions, size_t *out_count) {
    uint32_t pressed = new_mask & ~prev_mask;
    uint32_t released = prev_mask & ~new_mask;

    if (pad->context == PORT_CTX_SUSPEND) {
        return;
    }

    // Start wins over Select on simultaneous or active press
    if ((pressed & PORT_PAD_START) != 0) {
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_MAIN_MENU);
        pressed &= ~PORT_PAD_SELECT;
        if ((new_mask & PORT_PAD_SELECT) != 0) {
            pad->btns[BIT_SELECT].suppressed = true;
        }
    }

    if (pad->context == PORT_CTX_CUTSCENE) {
        if ((released & PORT_PAD_CROSS) != 0 &&
            (ts - pad->btns[BIT_CROSS].stable_onset_ms) < pad->cfg.tap_max_ms) {
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_CUTSCENE_SKIP);
        }
        if ((released & PORT_PAD_CIRCLE) != 0 &&
            (ts - pad->btns[BIT_CIRCLE].stable_onset_ms) < pad->cfg.tap_max_ms) {
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_CUTSCENE_SKIP);
        }
        return;
    }

    if (pad->context == PORT_CTX_UI || pad->context == PORT_CTX_MINIGAME) {
        if ((pressed & PORT_PAD_SELECT) != 0) {
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_CLOSE_INVENTORY);
        }
        if ((pressed & PORT_PAD_CROSS) != 0) {
            if ((new_mask & PORT_PAD_TRIANGLE) != 0) {
                pad->ui_left_mod_held = true;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_MOD_LEFT_DOWN);
            } else {
                pad->ui_left_held = true;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_LEFT_DOWN);
            }
        }
        if ((released & PORT_PAD_CROSS) != 0) {
            if (pad->ui_left_mod_held) {
                pad->ui_left_mod_held = false;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_MOD_LEFT_UP);
            }
            if (pad->ui_left_held) {
                pad->ui_left_held = false;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_LEFT_UP);
            }
        }
        if ((pressed & PORT_PAD_CIRCLE) != 0) {
            pad->ui_right_held = true;
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_RIGHT_DOWN);
        }
        if ((released & PORT_PAD_CIRCLE) != 0) {
            if (pad->ui_right_held) {
                pad->ui_right_held = false;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_RIGHT_UP);
            }
            if ((ts - pad->btns[BIT_CIRCLE].stable_onset_ms) < pad->cfg.tap_max_ms) {
                if (pad->context == PORT_CTX_MINIGAME) {
                    emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_MINIGAME_STOP);
                } else {
                    emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_CIRCLE_TAP);
                }
            }
        }
        if (pad->context == PORT_CTX_UI && (released & PORT_PAD_SQUARE) != 0 &&
            (ts - pad->btns[BIT_SQUARE].stable_onset_ms) < pad->cfg.tap_max_ms) {
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_UI_KBD_OVERLAY);
        }

        // L / R scroll in UI (L+R cancels)
        if (pad->context == PORT_CTX_UI) {
            bool l_down = (new_mask & PORT_PAD_L) != 0;
            bool r_down = (new_mask & PORT_PAD_R) != 0;
            if (l_down && !r_down) {
                if (pad->scroll_dir != -1) {
                    pad->scroll_dir = -1;
                    pad->scroll_next_ms = ts + pad->cfg.scroll_initial_ms;
                    emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_SCROLL_UP);
                }
            } else if (r_down && !l_down) {
                if (pad->scroll_dir != 1) {
                    pad->scroll_dir = 1;
                    pad->scroll_next_ms = ts + pad->cfg.scroll_initial_ms;
                    emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_SCROLL_DOWN);
                }
            } else {
                pad->scroll_dir = 0;
                pad->scroll_next_ms = 0;
            }
        }
        return;
    }

    // --- PORT_CTX_GAMEPLAY ---
    if ((pressed & PORT_PAD_SELECT) != 0) {
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_OPEN_INVENTORY);
    }
    if ((pressed & PORT_PAD_CROSS) != 0) {
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_JUMP);
    }
    if ((pressed & PORT_PAD_TRIANGLE) != 0) {
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_USE_ONCE);
    }
    if ((pressed & PORT_PAD_SQUARE) != 0) {
        pad->attack_held = true;
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_ATTACK_DOWN);
    }
    if ((released & PORT_PAD_SQUARE) != 0 && pad->attack_held) {
        pad->attack_held = false;
        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_ATTACK_UP);
    }

    // L / R turn (L+R neutral)
    {
        bool l_down = (new_mask & PORT_PAD_L) != 0;
        bool r_down = (new_mask & PORT_PAD_R) != 0;
        if (l_down && r_down) {
            if (pad->turn_left_held) {
                pad->turn_left_held = false;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_TURN_LEFT_UP);
            }
            if (pad->turn_right_held) {
                pad->turn_right_held = false;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_TURN_RIGHT_UP);
            }
        } else {
            if (l_down && !pad->turn_left_held) {
                pad->turn_left_held = true;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_TURN_LEFT_DOWN);
            } else if (!l_down && pad->turn_left_held) {
                pad->turn_left_held = false;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_TURN_LEFT_UP);
            }
            if (r_down && !pad->turn_right_held) {
                pad->turn_right_held = true;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_TURN_RIGHT_DOWN);
            } else if (!r_down && pad->turn_right_held) {
                pad->turn_right_held = false;
                emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_TURN_RIGHT_UP);
            }
        }
    }

    // Circle + D-pad chord state machine
    uint32_t dpad_bits = PORT_PAD_UP | PORT_PAD_DOWN | PORT_PAD_LEFT | PORT_PAD_RIGHT;
    uint32_t prev_dpad = prev_mask & dpad_bits;
    uint32_t new_dpad = new_mask & dpad_bits;
    uint32_t pressed_dpad = pressed & dpad_bits;
    uint32_t released_dpad = released & dpad_bits;

    if (is_dpad_ambiguous(new_dpad)) {
        // Opposing or diagonal D-pad cancels pending/lean until released
        pad->dpad_pending_dir = 0;
        pad->buffered_stance_dir = 0;
        pad->dpad_chord_suppressed = true;
        if (pad->lean_left_held) {
            pad->lean_left_held = false;
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_LEAN_LEFT_UP);
        }
        if (pad->lean_right_held) {
            pad->lean_right_held = false;
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_LEAN_RIGHT_UP);
        }
    }

    if ((pressed & PORT_PAD_CIRCLE) != 0) {
        if (prev_dpad != 0 && pressed_dpad == 0) {
            // Direction first, late Circle: cancel pending plain action and suppress chord until neutral
            pad->dpad_pending_dir = 0;
            pad->dpad_chord_suppressed = true;
            pad->circle_chord_reserved = true;
        } else if (new_dpad != 0 && !is_dpad_ambiguous(new_dpad)) {
            // Simultaneous Circle + Direction
            pad->circle_chord_reserved = true;
            pad->dpad_pending_dir = new_dpad;
            pad->dpad_pending_ms = ts;
        }
    } else if ((new_mask & PORT_PAD_CIRCLE) != 0 && pressed_dpad != 0 && !pad->dpad_chord_suppressed &&
               !is_dpad_ambiguous(new_dpad)) {
        // Circle-first + Direction edge: reserve Direction, consume Circle immediately
        pad->circle_chord_reserved = true;
        pad->dpad_pending_dir = pressed_dpad;
        pad->dpad_pending_ms = ts;
    }

    // Plain D-pad press (no Circle down)
    if ((new_mask & PORT_PAD_CIRCLE) == 0 && pressed_dpad != 0 && !is_dpad_ambiguous(new_dpad) &&
        !pad->dpad_chord_suppressed) {
        pad->dpad_pending_dir = pressed_dpad;
        pad->dpad_pending_ms = ts;
    }

    // D-pad release handling
    if (released_dpad != 0) {
        if ((released_dpad & PORT_PAD_LEFT) != 0 && pad->lean_left_held) {
            pad->lean_left_held = false;
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_LEAN_LEFT_UP);
        }
        if ((released_dpad & PORT_PAD_RIGHT) != 0 && pad->lean_right_held) {
            pad->lean_right_held = false;
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_LEAN_RIGHT_UP);
        }

        if (!pad->dpad_chord_suppressed) {
            if ((new_mask & PORT_PAD_CIRCLE) != 0 && pad->circle_chord_reserved) {
                // Short stance tap while Circle remains down
                if ((released_dpad == PORT_PAD_DOWN || released_dpad == PORT_PAD_UP) &&
                    pad->dpad_pending_dir == released_dpad &&
                    (ts - pad->dpad_pending_ms) < pad->cfg.tap_max_ms) {
                    if (pad->circle_hold_qualified) {
                        emit_action(out_actions, max_actions, out_count, ts,
                                    (released_dpad == PORT_PAD_DOWN) ? PORT_ACT_STANCE_LOWER
                                                                     : PORT_ACT_STANCE_HIGHER);
                    } else {
                        pad->buffered_stance_dir = released_dpad;
                    }
                    pad->dpad_pending_dir = 0;
                }
            } else if (!pad->circle_chord_reserved && pad->dpad_pending_dir == released_dpad) {
                // Plain D-pad tap (< 200 ms)
                if ((ts - pad->dpad_pending_ms) < pad->cfg.tap_max_ms) {
                    if (released_dpad == PORT_PAD_DOWN) {
                        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_TOGGLE_MOUSELOOK);
                    } else if (released_dpad == PORT_PAD_UP) {
                        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_TOGGLE_FLASHLIGHT);
                    } else if (released_dpad == PORT_PAD_LEFT) {
                        emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_WEAPON_PREV);
                    }
                }
                pad->dpad_pending_dir = 0;
            }
        }
    }

    // Circle release handling
    if ((released & PORT_PAD_CIRCLE) != 0) {
        if (pad->lean_left_held) {
            pad->lean_left_held = false;
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_LEAN_LEFT_UP);
        }
        if (pad->lean_right_held) {
            pad->lean_right_held = false;
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_LEAN_RIGHT_UP);
        }
        if (!pad->circle_chord_reserved && !pad->btns[BIT_CIRCLE].hold_fired &&
            (ts - pad->btns[BIT_CIRCLE].stable_onset_ms) < pad->cfg.tap_max_ms) {
            emit_action(out_actions, max_actions, out_count, ts, PORT_ACT_REJECT_OVERLAY);
        }
        // Early Circle release cancels buffered stance tap & pending chord
        pad->circle_chord_reserved = false;
        pad->circle_hold_qualified = false;
        pad->buffered_stance_dir = 0;
        pad->dpad_pending_dir = 0;
    }

    // Clear suppression only when both Circle and D-pad return to neutral
    if (new_dpad == 0 && (new_mask & PORT_PAD_CIRCLE) == 0) {
        pad->dpad_chord_suppressed = false;
    }
}

static void process_debounced_to(PortPad *pad, uint64_t target_ms, PortPadAction *out_actions,
                                 size_t max_actions, size_t *out_count) {
    // Advance button debounce expirations and deadlines strictly in chronological order.
    for (;;) {
        uint64_t next_ev = target_ms + 1;
        for (int i = 0; i < NUM_PAD_BUTTONS; i++) {
            PortPadBtnState *b = &pad->btns[i];
            if (b->raw_down != b->stable_down) {
                uint64_t t_deb = b->raw_change_ms + pad->cfg.debounce_ms;
                if (t_deb <= target_ms && t_deb < next_ev) {
                    next_ev = t_deb;
                }
            }
        }
        if (next_ev > target_ms) {
            break;
        }

        // Advance hold deadlines up to next_ev BEFORE processing edge at equality.
        advance_deadlines(pad, next_ev, out_actions, max_actions, out_count);

        uint32_t prev_mask = stable_mask(pad);
        for (int i = 0; i < NUM_PAD_BUTTONS; i++) {
            PortPadBtnState *b = &pad->btns[i];
            if (b->raw_down != b->stable_down &&
                (b->raw_change_ms + pad->cfg.debounce_ms) == next_ev) {
                b->stable_down = b->raw_down;
                if (b->stable_down) {
                    b->stable_onset_ms = b->raw_change_ms;
                    b->hold_fired = false;
                } else {
                    b->suppressed = false;
                    b->hold_fired = false;
                }
            }
        }
        uint32_t new_mask = stable_mask(pad);
        if (new_mask != prev_mask) {
            handle_debounced_edges(pad, prev_mask, new_mask, next_ev, out_actions, max_actions, out_count);
        }
    }

    advance_deadlines(pad, target_ms, out_actions, max_actions, out_count);
}

int port_pad_step(PortPad *pad, uint64_t up_to_ms, PortPadAction *out_actions, size_t max_actions,
                  size_t *out_count) {
    if (pad == NULL || !pad->initialized || out_count == NULL) {
        return -1;
    }
    *out_count = 0;

    if (pad->overflow_latched) {
        pad->overflow_latched = false;
        release_active_holds(pad, up_to_ms, out_actions, max_actions, out_count);
        clear_chord_and_pending(pad);
        for (int i = 0; i < NUM_PAD_BUTTONS; i++) {
            pad->btns[i].raw_down = false;
            pad->btns[i].stable_down = false;
            pad->btns[i].suppressed = false;
            pad->btns[i].hold_fired = false;
        }
        pad->nub_require_neutral = true;
        pad->nub_active = false;
        pad->nub_x = 0.0f;
        pad->nub_y = 0.0f;
        pad->nub_mag = 0.0f;
        emit_action(out_actions, max_actions, out_count, up_to_ms, PORT_ACT_CANCEL_ALL);
        pad->last_step_ms = up_to_ms;
        return 0;
    }

    while (pad->q_count > 0 && pad->queue[pad->q_head].timestamp_ms <= up_to_ms) {
        PortPadSample s = pad->queue[pad->q_head];
        pad->q_head = (pad->q_head + 1) % PORT_PAD_QUEUE_CAP;
        pad->q_count--;

        if (s.timestamp_ms > 0) {
            process_debounced_to(pad, s.timestamp_ms, out_actions, max_actions, out_count);
        }

        for (int i = 0; i < NUM_PAD_BUTTONS; i++) {
            bool down = (s.buttons & (1u << i)) != 0;
            if (down != pad->btns[i].raw_down) {
                pad->btns[i].raw_down = down;
                pad->btns[i].raw_change_ms = s.timestamp_ms;
            }
        }
        port_pad_normalize_nub(pad, s.lx, s.ly, s.timestamp_ms);
    }

    process_debounced_to(pad, up_to_ms, out_actions, max_actions, out_count);
    pad->last_step_ms = up_to_ms;
    return 0;
}

static const char *action_name(PortPadActionType t) {
    switch (t) {
    case PORT_ACT_JUMP: return "JUMP";
    case PORT_ACT_ATTACK_DOWN: return "ATK_DN";
    case PORT_ACT_ATTACK_UP: return "ATK_UP";
    case PORT_ACT_USE_ONCE: return "USE";
    case PORT_ACT_TURN_LEFT_DOWN: return "TRNL_DN";
    case PORT_ACT_TURN_LEFT_UP: return "TRNL_UP";
    case PORT_ACT_TURN_RIGHT_DOWN: return "TRNR_DN";
    case PORT_ACT_TURN_RIGHT_UP: return "TRNR_UP";
    case PORT_ACT_OPEN_INVENTORY: return "INV_OPEN";
    case PORT_ACT_CLOSE_INVENTORY: return "INV_CLOSE";
    case PORT_ACT_MAIN_MENU: return "MENU";
    case PORT_ACT_REJECT_OVERLAY: return "REJECT";
    case PORT_ACT_STANCE_LOWER: return "STANCE_DN";
    case PORT_ACT_STANCE_HIGHER: return "STANCE_UP";
    case PORT_ACT_LEAN_LEFT_DOWN: return "LEANL_DN";
    case PORT_ACT_LEAN_LEFT_UP: return "LEANL_UP";
    case PORT_ACT_LEAN_RIGHT_DOWN: return "LEANR_DN";
    case PORT_ACT_LEAN_RIGHT_UP: return "LEANR_UP";
    case PORT_ACT_TOGGLE_MOUSELOOK: return "LOOK";
    case PORT_ACT_TOGGLE_FLASHLIGHT: return "LIGHT";
    case PORT_ACT_WEAPON_PREV: return "WEAP_PREV";
    case PORT_ACT_WEAPON_NEXT: return "WEAP_NEXT";
    case PORT_ACT_UI_LEFT_DOWN: return "UI_LDN";
    case PORT_ACT_UI_LEFT_UP: return "UI_LUP";
    case PORT_ACT_UI_MOD_LEFT_DOWN: return "UI_MLDN";
    case PORT_ACT_UI_MOD_LEFT_UP: return "UI_MLUP";
    case PORT_ACT_UI_RIGHT_DOWN: return "UI_RDN";
    case PORT_ACT_UI_RIGHT_UP: return "UI_RUP";
    case PORT_ACT_UI_CIRCLE_TAP: return "UI_CTAP";
    case PORT_ACT_UI_KBD_OVERLAY: return "UI_KBD";
    case PORT_ACT_SCROLL_UP: return "SCR_UP";
    case PORT_ACT_SCROLL_DOWN: return "SCR_DN";
    case PORT_ACT_MINIGAME_STOP: return "MG_STOP";
    case PORT_ACT_CUTSCENE_SKIP: return "CUT_SKIP";
    case PORT_ACT_CANCEL_ALL: return "CANCEL";
    default: return "NONE";
    }
}

size_t port_pad_serialize_actions(const PortPadAction *actions, size_t count, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap == 0) {
        return 0;
    }
    size_t pos = 0;
    out_buf[0] = '\0';
    for (size_t i = 0; i < count; i++) {
        int n = snprintf(out_buf + pos, out_cap - pos, "%s%llu:%s", (i > 0) ? "," : "",
                         (unsigned long long)actions[i].timestamp_ms, action_name(actions[i].type));
        if (n < 0 || (size_t)n >= out_cap - pos) {
            break;
        }
        pos += (size_t)n;
    }
    return pos;
}

// --- Deterministic multi-rate replay self-test (shared by host oracle and PSP) ---

static int replay_trace_at_period(uint32_t step_ms, char *out_trace, size_t out_cap) {
    static const PortPadSample trace[] = {
        // 1. 11ms bounce on Cross (ignored), then 12ms+ stable tap -> JUMP at onset 120
        {100, PORT_PAD_CROSS, 128, 128},
        {111, 0, 128, 128},
        {120, PORT_PAD_CROSS, 128, 128},
        {180, 0, 128, 128},
        // 2. Right hold boundary: onset 300, release at 500 (exact 200ms) -> WEAP_NEXT at 500, no tap
        {300, PORT_PAD_RIGHT, 128, 128},
        {500, 0, 128, 128},
        // 3. Down tap (199ms): onset 600, release at 799 -> LOOK
        {600, PORT_PAD_DOWN, 128, 128},
        {799, 0, 128, 128},
        // 4. Circle-first + buffered Up stance tap, qualified at Circle 200ms
        {900, PORT_PAD_CIRCLE, 128, 128},
        {920, PORT_PAD_CIRCLE | PORT_PAD_UP, 128, 128},
        {980, PORT_PAD_CIRCLE, 128, 128},
        {1200, 0, 128, 128},
        // 5. Circle + Left lean hold >=200ms -> LEANL_DN then LEANL_UP
        {1300, PORT_PAD_CIRCLE | PORT_PAD_LEFT, 128, 128},
        {1550, 0, 128, 128},
        // 6. Early Circle release cancels stance tap
        {1650, PORT_PAD_CIRCLE | PORT_PAD_DOWN, 128, 128},
        {1700, PORT_PAD_DOWN, 128, 128},
        {1800, 0, 128, 128},
        // 7. Direction first, late Circle suppresses chord; Start wins over Select
        {1900, PORT_PAD_LEFT, 128, 128},
        {1940, PORT_PAD_LEFT | PORT_PAD_CIRCLE, 128, 128},
        {2100, 0, 128, 128},
        {2200, PORT_PAD_START | PORT_PAD_SELECT, 128, 128},
        {2260, 0, 128, 128},
    };
    const size_t n_samples = sizeof(trace) / sizeof(trace[0]);

    PortPad pad;
    if (port_pad_init(&pad, NULL) != 0) {
        return -1;
    }

    PortPadAction all_actions[64];
    size_t total = 0;
    size_t pushed = 0;

    for (uint64_t t = 0; t <= 2400ULL; t += step_ms) {
        while (pushed < n_samples && trace[pushed].timestamp_ms <= t) {
            if (port_pad_push_sample(&pad, &trace[pushed]) < 0) {
                return -2;
            }
            pushed++;
        }
        PortPadAction step_acts[16];
        size_t scount = 0;
        if (port_pad_step(&pad, t, step_acts, 16, &scount) != 0) {
            return -3;
        }
        for (size_t i = 0; i < scount && total < 64; i++) {
            all_actions[total++] = step_acts[i];
        }
    }

    port_pad_serialize_actions(all_actions, total, out_trace, out_cap);
    return (int)total;
}

int port_pad_run_self_test(char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap == 0) {
        return -1;
    }

    char trace60[512];
    char trace30[512];
    char trace15[512];
    int n60 = replay_trace_at_period(16, trace60, sizeof(trace60)); // ~60 Hz
    int n30 = replay_trace_at_period(33, trace30, sizeof(trace30)); // ~30 Hz
    int n15 = replay_trace_at_period(66, trace15, sizeof(trace15)); // ~15 Hz
    if (n60 <= 0 || n30 != n60 || n15 != n60 || strcmp(trace60, trace30) != 0 || strcmp(trace60, trace15) != 0) {
        snprintf(out_buf, out_cap, "PAD_ERR: rate mismatch n=(%d,%d,%d)\n60:%s\n30:%s\n15:%s\n",
                 n60, n30, n15, trace60, trace30, trace15);
        return -2;
    }

    // Verify radial deadzone hysteresis (0.18 enter, 0.14 exit) + 400ms boost + mode switch + overflow cancel
    PortPad pad;
    port_pad_init(&pad, NULL);
    port_pad_normalize_nub(&pad, 145, 128, 10); // ~0.134 < 0.18 -> inactive
    bool dz_idle = !pad.nub_active;
    port_pad_normalize_nub(&pad, 255, 128, 20); // 1.0 >= 0.18 -> active, boost start
    bool dz_active = pad.nub_active && !pad.boost_active;
    port_pad_normalize_nub(&pad, 148, 128, 30); // ~0.157 > 0.14 -> stays active (hysteresis), resets boost
    bool dz_hyst = pad.nub_active;
    port_pad_normalize_nub(&pad, 255, 128, 430); // start >= 0.8 hold
    port_pad_normalize_nub(&pad, 255, 128, 830); // >= 400ms above 0.8 -> boost active
    bool dz_boost = pad.boost_active;

    // Duplicate timestamp ignore & overflow safe cancel
    PortPadSample s0 = {100, PORT_PAD_SQUARE, 255, 128};
    PortPadSample sdup = {100, PORT_PAD_CROSS, 128, 128};
    port_pad_push_sample(&pad, &s0);
    int dup_rc = port_pad_push_sample(&pad, &sdup);
    PortPadAction acts[8];
    size_t acount = 0;
    port_pad_step(&pad, 120, acts, 8, &acount);

    // Context switch mid-attack must emit ATK_UP + CANCEL
    size_t ctx_count = 0;
    port_pad_set_context(&pad, PORT_CTX_UI, 130, acts, 8, &ctx_count);
    bool ctx_ok = (ctx_count == 2 && acts[0].type == PORT_ACT_ATTACK_UP && acts[1].type == PORT_ACT_CANCEL_ALL);

    // Push > PORT_PAD_QUEUE_CAP samples to force overflow safe cancel
    int ovf_rc = 0;
    for (int i = 0; i < PORT_PAD_QUEUE_CAP + 2; i++) {
        PortPadSample si = {(uint64_t)(200 + i), PORT_PAD_CROSS, 255, 128};
        int r = port_pad_push_sample(&pad, &si);
        if (r < 0) {
            ovf_rc = r;
            break;
        }
    }
    size_t ovf_count = 0;
    port_pad_step(&pad, 500, acts, 8, &ovf_count);
    bool ovf_ok = (ovf_rc == -2 && ovf_count == 1 && acts[0].type == PORT_ACT_CANCEL_ALL);

    if (!dz_idle || !dz_active || !dz_hyst || !dz_boost || dup_rc != 1 || !ctx_ok || !ovf_ok) {
        snprintf(out_buf, out_cap,
                 "PAD_ERR: dz=(%d,%d,%d,%d) dup=%d ctx=%d ovf=%d\n",
                 (int)dz_idle, (int)dz_active, (int)dz_hyst, (int)dz_boost, dup_rc, (int)ctx_ok, (int)ovf_ok);
        return -3;
    }

    int written = snprintf(out_buf, out_cap,
                           "PAD_REPLAY(%d): %s\n"
                           "PAD_NUB_OVF: dz=OK hyst=OK boost=OK dup=%d ctx=OK ovf=OK\n",
                           n60, trace60, dup_rc);
    if (written < 0 || (size_t)written >= out_cap) {
        return -4;
    }
    return 0;
}

#ifdef SHOCKOLATE_PAD_HOST_MAIN
int main(void) {
    char buf[1024];
    int rc = port_pad_run_self_test(buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "PAD_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sPAD_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
