#ifndef SHOCKOLATE_PORT_POINTER_H
#define SHOCKOLATE_PORT_POINTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "port/pad.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_PSP_SCREEN_W 480
#define PORT_PSP_SCREEN_H 272
#define PORT_PTR_MAX_OWNERS 8
#define PORT_PTR_EVENT_CAP 64
#define PORT_PTR_MAX_DT_MS 50u
#define PORT_PTR_BASE_SPEED_PX_S 300.0f
#define PORT_PTR_BOOST_MULT 1.5f

typedef enum PortPointerOwnerId {
    PORT_PTR_OWNER_GAMEPLAY = 0,
    PORT_PTR_OWNER_SETUP = 1,
    PORT_PTR_OWNER_INVENTORY = 2,
    PORT_PTR_OWNER_MFD = 3,
    PORT_PTR_OWNER_DIALOG = 4,
    PORT_PTR_OWNER_MINIGAME = 5
} PortPointerOwnerId;

typedef enum PortPointerEventType {
    PORT_PTR_EV_NONE = 0,
    PORT_PTR_EV_MOVE,
    PORT_PTR_EV_LEFT_DOWN,
    PORT_PTR_EV_LEFT_UP,
    PORT_PTR_EV_MOD_LEFT_DOWN,
    PORT_PTR_EV_MOD_LEFT_UP,
    PORT_PTR_EV_RIGHT_DOWN,
    PORT_PTR_EV_RIGHT_UP,
    PORT_PTR_EV_SCROLL_UP,
    PORT_PTR_EV_SCROLL_DOWN,
    PORT_PTR_EV_CANCEL_UNHANDLED,
    PORT_PTR_EV_MINIGAME_STOP
} PortPointerEventType;

typedef struct PortViewport {
    int screen_w;
    int screen_h;
    int canvas_w;
    int canvas_h;
    int dst_x;
    int dst_y;
    int dst_w;
    int dst_h;
} PortViewport;

typedef struct PortPointerEvent {
    uint64_t timestamp_ms;
    PortPointerOwnerId owner;
    PortPointerEventType type;
    int x;
    int y;
} PortPointerEvent;

typedef struct PortPointerSink {
    PortPointerEvent events[PORT_PTR_EVENT_CAP];
    size_t count;
    size_t dropped;
    bool auto_handle_right_tap;
    bool last_right_tap_handled;
} PortPointerSink;

typedef struct PortPointerOwnerState {
    PortPointerOwnerId id;
    PortPadContext pad_ctx;
    int x;
    int y;
    float frac_x;
    float frac_y;
} PortPointerOwnerState;

typedef struct PortPointer {
    bool initialized;
    PortViewport viewport;
    PortPointerOwnerState stack[PORT_PTR_MAX_OWNERS];
    size_t depth;

    bool has_last_step_ms;
    uint64_t last_step_ms;
    uint64_t last_generation_id;

    bool left_captured;
    bool mod_left_captured;
    bool right_captured;
    PortPointerOwnerId capture_owner;
} PortPointer;

void port_viewport_init(PortViewport *vp, int screen_w, int screen_h, int canvas_w, int canvas_h);
void port_viewport_logical_to_screen(const PortViewport *vp, int lx, int ly, int *out_sx, int *out_sy);
void port_viewport_screen_to_logical(const PortViewport *vp, int sx, int sy, int *out_lx, int *out_ly);

int port_pointer_init(PortPointer *ptr, int canvas_w, int canvas_h);
int port_pointer_push_owner(PortPointer *ptr, PortPad *pad, PortPointerOwnerId owner, PortPadContext pad_ctx,
                            uint64_t timestamp_ms, PortPointerSink *sink);
int port_pointer_pop_owner(PortPointer *ptr, PortPad *pad, uint64_t timestamp_ms, PortPointerSink *sink);

int port_pointer_pump_generation(PortPointer *ptr, PortPad *pad, uint64_t generation_id, uint64_t now_ms,
                                 PortPointerSink *sink, PortPadAction *out_gameplay_actions,
                                 size_t max_gameplay_actions, size_t *out_gameplay_count);

int port_pointer_run_self_test(char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_POINTER_H
