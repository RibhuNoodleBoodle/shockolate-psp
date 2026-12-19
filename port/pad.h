#ifndef SHOCKOLATE_PORT_PAD_H
#define SHOCKOLATE_PORT_PAD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_PAD_QUEUE_CAP 64

enum {
    PORT_PAD_UP = 1u << 0,
    PORT_PAD_DOWN = 1u << 1,
    PORT_PAD_LEFT = 1u << 2,
    PORT_PAD_RIGHT = 1u << 3,
    PORT_PAD_CROSS = 1u << 4,
    PORT_PAD_CIRCLE = 1u << 5,
    PORT_PAD_SQUARE = 1u << 6,
    PORT_PAD_TRIANGLE = 1u << 7,
    PORT_PAD_L = 1u << 8,
    PORT_PAD_R = 1u << 9,
    PORT_PAD_START = 1u << 10,
    PORT_PAD_SELECT = 1u << 11
};

typedef enum PortPadContext {
    PORT_CTX_GAMEPLAY = 0,
    PORT_CTX_UI = 1,
    PORT_CTX_MINIGAME = 2,
    PORT_CTX_CUTSCENE = 3,
    PORT_CTX_SUSPEND = 4
} PortPadContext;

typedef enum PortPadActionType {
    PORT_ACT_NONE = 0,
    PORT_ACT_JUMP,
    PORT_ACT_ATTACK_DOWN,
    PORT_ACT_ATTACK_UP,
    PORT_ACT_USE_ONCE,
    PORT_ACT_TURN_LEFT_DOWN,
    PORT_ACT_TURN_LEFT_UP,
    PORT_ACT_TURN_RIGHT_DOWN,
    PORT_ACT_TURN_RIGHT_UP,
    PORT_ACT_OPEN_INVENTORY,
    PORT_ACT_CLOSE_INVENTORY,
    PORT_ACT_MAIN_MENU,
    PORT_ACT_REJECT_OVERLAY,
    PORT_ACT_STANCE_LOWER,
    PORT_ACT_STANCE_HIGHER,
    PORT_ACT_LEAN_LEFT_DOWN,
    PORT_ACT_LEAN_LEFT_UP,
    PORT_ACT_LEAN_RIGHT_DOWN,
    PORT_ACT_LEAN_RIGHT_UP,
    PORT_ACT_TOGGLE_MOUSELOOK,
    PORT_ACT_TOGGLE_FLASHLIGHT,
    PORT_ACT_WEAPON_PREV,
    PORT_ACT_WEAPON_NEXT,
    PORT_ACT_UI_LEFT_DOWN,
    PORT_ACT_UI_LEFT_UP,
    PORT_ACT_UI_MOD_LEFT_DOWN,
    PORT_ACT_UI_MOD_LEFT_UP,
    PORT_ACT_UI_RIGHT_DOWN,
    PORT_ACT_UI_RIGHT_UP,
    PORT_ACT_UI_CIRCLE_TAP,
    PORT_ACT_UI_KBD_OVERLAY,
    PORT_ACT_SCROLL_UP,
    PORT_ACT_SCROLL_DOWN,
    PORT_ACT_MINIGAME_STOP,
    PORT_ACT_CUTSCENE_SKIP,
    PORT_ACT_CANCEL_ALL
} PortPadActionType;

typedef struct PortPadSample {
    uint64_t timestamp_ms;
    uint32_t buttons;
    uint8_t lx;
    uint8_t ly;
} PortPadSample;

typedef struct PortPadAction {
    uint64_t timestamp_ms;
    PortPadActionType type;
} PortPadAction;

typedef struct PortPadConfig {
    uint32_t debounce_ms;
    uint32_t tap_max_ms;
    uint32_t boost_delay_ms;
    uint32_t scroll_initial_ms;
    uint32_t scroll_repeat_ms;
    float deadzone_enter;
    float deadzone_exit;
    float boost_threshold;
} PortPadConfig;

typedef struct PortPadBtnState {
    bool raw_down;
    bool stable_down;
    uint64_t raw_change_ms;
    uint64_t stable_onset_ms;
    bool hold_fired;
    bool suppressed;
} PortPadBtnState;

typedef struct PortPad {
    bool initialized;
    PortPadConfig cfg;
    PortPadContext context;

    PortPadSample queue[PORT_PAD_QUEUE_CAP];
    size_t q_head;
    size_t q_tail;
    size_t q_count;

    bool has_last_sample_ts;
    uint64_t last_sample_ts;
    uint64_t last_step_ms;
    bool overflow_latched;

    PortPadBtnState btns[12];
    uint32_t suppress_mask;
    bool nub_require_neutral;

    // Analog nub normalized state
    bool nub_active;
    float nub_x;
    float nub_y;
    float nub_mag;
    uint64_t boost_start_ms;
    bool boost_active;

    // Gameplay hold states
    bool attack_held;
    bool turn_left_held;
    bool turn_right_held;
    bool lean_left_held;
    bool lean_right_held;

    // UI drag/scroll states
    bool ui_left_held;
    bool ui_left_mod_held;
    bool ui_right_held;
    uint64_t scroll_next_ms;
    int scroll_dir; // -1 up, +1 down, 0 none

    // Circle + D-pad chord state machine
    bool circle_chord_reserved;
    bool circle_hold_qualified;
    bool dpad_chord_suppressed;
    uint32_t dpad_pending_dir; // PORT_PAD_UP/DOWN/LEFT/RIGHT
    uint64_t dpad_pending_ms;
    uint32_t buffered_stance_dir; // PORT_PAD_UP or PORT_PAD_DOWN
} PortPad;

PortPadConfig port_pad_default_config(void);
int port_pad_init(PortPad *pad, const PortPadConfig *cfg);
void port_pad_reset(PortPad *pad);

int port_pad_push_sample(PortPad *pad, const PortPadSample *sample);
int port_pad_set_context(PortPad *pad, PortPadContext new_ctx, uint64_t timestamp_ms,
                         PortPadAction *out_actions, size_t max_actions, size_t *out_count);
int port_pad_step(PortPad *pad, uint64_t up_to_ms, PortPadAction *out_actions, size_t max_actions,
                  size_t *out_count);

void port_pad_normalize_nub(PortPad *pad, uint8_t lx, uint8_t ly, uint64_t timestamp_ms);
size_t port_pad_serialize_actions(const PortPadAction *actions, size_t count, char *out_buf, size_t out_cap);
int port_pad_run_self_test(char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_PAD_H
