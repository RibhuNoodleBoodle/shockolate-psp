#ifndef SHOCKOLATE_PORT_MENU_H
#define SHOCKOLATE_PORT_MENU_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "port/pad.h"
#include "port/pointer.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum PortMenuStatus {
    PORT_MENU_OK = 0,
    PORT_MENU_ERR_INVALID = -1,
    PORT_MENU_ERR_FULL = -2,
    PORT_MENU_ERR_EMPTY = -3,
    PORT_MENU_ERR_INVISIBLE = -4,
    PORT_MENU_ERR_STATE = -5
} PortMenuStatus;

typedef enum PortMenuMode {
    PORT_MENU_MODE_SETUP = 0,
    PORT_MENU_MODE_GAMEPLAY = 1,
    PORT_MENU_MODE_MAIN_MENU = 2,
    PORT_MENU_MODE_INVENTORY = 3,
    PORT_MENU_MODE_MAP = 4,
    PORT_MENU_MODE_MFD = 5,
    PORT_MENU_MODE_DIALOG = 6
} PortMenuMode;

#define PORT_MENU_STACK_MAX 8
#define PORT_MENU_INV_SLOTS 8
#define PORT_MENU_KEYPAD_MAX 8

typedef struct PortMenuRect {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
} PortMenuRect;

typedef struct PortMenuLayer {
    PortMenuMode mode;
    PortPointerOwnerId owner;
    PortMenuRect bounds;
    bool visible;
    bool modal;
    uint16_t cursor_depth;
} PortMenuLayer;

typedef struct PortMenuItem {
    bool occupied;
    uint16_t item_id;
    char label[16];
} PortMenuItem;

typedef struct PortMenuCounters {
    uint32_t mode_opens;
    uint32_t mode_closes;
    uint32_t cursor_pushes;
    uint32_t cursor_pops;
    uint32_t drag_starts;
    uint32_t drag_drops;
    uint32_t drag_cancels;
    uint32_t keypad_digits;
    uint32_t keypad_clears;
    uint32_t keypad_accepts;
    uint32_t scroll_up_count;
    uint32_t scroll_down_count;
    uint32_t right_handled;
    uint32_t right_rejects;
    uint32_t invisible_blocked;
    uint32_t gp_blocked_in_ui;
} PortMenuCounters;

typedef struct PortMenuSystem {
    bool initialized;
    PortPad pad;
    PortPointer pointer;
    PortPointerSink sink;

    PortMenuLayer stack[PORT_MENU_STACK_MAX];
    size_t depth;

    // Inventory state & drag-and-drop capture
    PortMenuItem inv_slots[PORT_MENU_INV_SLOTS];
    bool dragging;
    int drag_src_slot;
    PortMenuItem drag_item;
    int32_t inv_scroll;

    // Map & MFD state
    int32_t map_zoom;
    int32_t map_pan_x;
    int32_t map_pan_y;
    uint8_t mfd_left_tab;
    uint8_t mfd_right_tab;

    // Keypad state (inside MFD/Dialog)
    char keypad_buf[PORT_MENU_KEYPAD_MAX];
    size_t keypad_len;
    bool keypad_matched;

    // Guard against held inputs leaking across UI <-> gameplay transitions
    bool gameplay_blocked_until_neutral;
    uint32_t gp_fire_leak_count;
    uint32_t gp_move_leak_count;

    uint64_t next_gen;
    PortMenuCounters counts;
    uint32_t trace_crc;
} PortMenuSystem;

int port_menu_init(PortMenuSystem *sys);
void port_menu_shutdown(PortMenuSystem *sys);

int port_menu_push_mode(PortMenuSystem *sys, PortMenuMode mode, bool visible, uint64_t ts_ms);
int port_menu_pop_mode(PortMenuSystem *sys, uint64_t ts_ms);
int port_menu_set_top_visible(PortMenuSystem *sys, bool visible);
PortMenuMode port_menu_active_mode(const PortMenuSystem *sys);

int port_menu_push_sample_and_step(PortMenuSystem *sys, uint64_t ts_ms, uint32_t buttons,
                                   uint8_t lx, uint8_t ly, int set_x, int set_y,
                                   bool force_aim);

int port_menu_run_self_test(const char *read_root, bool present_on_ge, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_MENU_H
