#include "port/menu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lg_types.h"
#include "lg.h"
#include "2d.h"
#include "port/frame.h"
#include "port/pad.h"
#include "port/pointer.h"
#include "port/psp/canvas.h"
#include "port/psp/ge.h"

#define MENU_KEYPAD_TARGET "451"

// Fixed layout rects on 320x200 indexed canvas
static const PortMenuRect k_inv_slot_rects[PORT_MENU_INV_SLOTS] = {
    {36, 118, 40, 24}, {84, 118, 40, 24}, {132, 118, 40, 24}, {180, 118, 40, 24},
    {36, 150, 40, 24}, {84, 150, 40, 24}, {132, 150, 40, 24}, {180, 150, 40, 24},
};

typedef struct KeypadCell {
    PortMenuRect rect;
    char key; // '0'..'9', 'C' (CLR), 'K' (OK)
} KeypadCell;

// 3x4 keypad grid inside MFD/Dialog (12 keys)
static const KeypadCell k_keypad_cells[12] = {
    {{226, 44, 22, 18}, '1'}, {{252, 44, 22, 18}, '2'}, {{278, 44, 22, 18}, '3'},
    {{226, 66, 22, 18}, '4'}, {{252, 66, 22, 18}, '5'}, {{278, 66, 22, 18}, '6'},
    {{226, 88, 22, 18}, '7'}, {{252, 88, 22, 18}, '8'}, {{278, 88, 22, 18}, '9'},
    {{226, 110, 22, 18}, 'C'}, {{252, 110, 22, 18}, '0'}, {{278, 110, 22, 18}, 'K'},
};

// Right-click inspect region in Inventory; clicks elsewhere in UI are unhandled right taps -> reject
static const PortMenuRect k_inv_inspect_rect = {36, 118, 184, 56};

static uint32_t menu_crc32_u32(uint32_t crc, uint32_t v) {
    crc ^= v;
    for (int b = 0; b < 8; b++) {
        uint32_t m = (uint32_t)(-(int32_t)(crc & 1u));
        crc = (crc >> 1) ^ (0xEDB88320u & m);
    }
    return crc;
}

static bool menu_pt_in_rect(int x, int y, PortMenuRect r) {
    return (x >= r.x && y >= r.y && x < (r.x + r.w) && y < (r.y + r.h));
}

static PortPointerOwnerId menu_owner_for_mode(PortMenuMode mode) {
    switch (mode) {
    case PORT_MENU_MODE_GAMEPLAY:
        return PORT_PTR_OWNER_GAMEPLAY;
    case PORT_MENU_MODE_SETUP:
    case PORT_MENU_MODE_MAIN_MENU:
        return PORT_PTR_OWNER_SETUP;
    case PORT_MENU_MODE_INVENTORY:
        return PORT_PTR_OWNER_INVENTORY;
    case PORT_MENU_MODE_MAP:
    case PORT_MENU_MODE_MFD:
        return PORT_PTR_OWNER_MFD;
    case PORT_MENU_MODE_DIALOG:
    default:
        return PORT_PTR_OWNER_DIALOG;
    }
}

static PortPadContext menu_pad_ctx_for_mode(PortMenuMode mode) {
    return (mode == PORT_MENU_MODE_GAMEPLAY) ? PORT_CTX_GAMEPLAY : PORT_CTX_UI;
}

static PortMenuRect menu_bounds_for_mode(PortMenuMode mode) {
    switch (mode) {
    case PORT_MENU_MODE_INVENTORY: {
        PortMenuRect r = {28, 108, 200, 76};
        return r;
    }
    case PORT_MENU_MODE_MFD: {
        PortMenuRect r = {218, 36, 90, 102};
        return r;
    }
    case PORT_MENU_MODE_MAP: {
        PortMenuRect r = {24, 24, 272, 152};
        return r;
    }
    case PORT_MENU_MODE_DIALOG: {
        PortMenuRect r = {64, 48, 240, 100};
        return r;
    }
    default: {
        PortMenuRect r = {0, 0, 320, 200};
        return r;
    }
    }
}

static int menu_find_inv_slot_at(int x, int y) {
    for (int i = 0; i < PORT_MENU_INV_SLOTS; i++) {
        if (menu_pt_in_rect(x, y, k_inv_slot_rects[i])) {
            return i;
        }
    }
    return -1;
}

static void menu_cancel_drag(PortMenuSystem *sys) {
    if (!sys->dragging) {
        return;
    }
    if (sys->drag_src_slot >= 0 && sys->drag_src_slot < PORT_MENU_INV_SLOTS &&
        !sys->inv_slots[sys->drag_src_slot].occupied) {
        sys->inv_slots[sys->drag_src_slot] = sys->drag_item;
    }
    memset(&sys->drag_item, 0, sizeof(sys->drag_item));
    sys->drag_src_slot = -1;
    sys->dragging = false;
    sys->counts.drag_cancels++;
}

int port_menu_init(PortMenuSystem *sys) {
    if (sys == NULL) {
        return PORT_MENU_ERR_INVALID;
    }
    memset(sys, 0, sizeof(*sys));
    PortPadConfig pcfg = port_pad_default_config();
    if (port_pad_init(&sys->pad, &pcfg) != 0) {
        return PORT_MENU_ERR_STATE;
    }
    if (port_pointer_init(&sys->pointer, 320, 200) != 0) {
        return PORT_MENU_ERR_STATE;
    }

    sys->map_zoom = 2;
    sys->drag_src_slot = -1;
    sys->trace_crc = 0x51A09E2Bu;

    // Boot directly into SETUP mode per M19 architecture ("Enter setup at boot").
    sys->stack[0].mode = PORT_MENU_MODE_SETUP;
    sys->stack[0].owner = PORT_PTR_OWNER_SETUP;
    sys->stack[0].bounds = menu_bounds_for_mode(PORT_MENU_MODE_SETUP);
    sys->stack[0].visible = true;
    sys->stack[0].modal = true;
    sys->depth = 1;

    port_pointer_push_owner(&sys->pointer, &sys->pad, PORT_PTR_OWNER_SETUP, PORT_CTX_UI, 0u,
                            &sys->sink);

    sys->initialized = true;
    return PORT_MENU_OK;
}

void port_menu_shutdown(PortMenuSystem *sys) {
    if (sys == NULL) {
        return;
    }
    menu_cancel_drag(sys);
    memset(sys, 0, sizeof(*sys));
}

int port_menu_push_mode(PortMenuSystem *sys, PortMenuMode mode, bool visible, uint64_t ts_ms) {
    if (sys == NULL || !sys->initialized) {
        return PORT_MENU_ERR_INVALID;
    }
    if (sys->depth >= PORT_MENU_STACK_MAX) {
        return PORT_MENU_ERR_FULL;
    }

    // Cancel any active drag capture safely before pushing an overlapping modal/menu layer.
    menu_cancel_drag(sys);

    PortPointerOwnerId owner = menu_owner_for_mode(mode);
    PortPadContext pctx = menu_pad_ctx_for_mode(mode);
    if (port_pointer_push_owner(&sys->pointer, &sys->pad, owner, pctx, ts_ms, &sys->sink) != 0) {
        return PORT_MENU_ERR_STATE;
    }

    PortMenuLayer *layer = &sys->stack[sys->depth];
    layer->mode = mode;
    layer->owner = owner;
    layer->bounds = menu_bounds_for_mode(mode);
    layer->visible = visible;
    layer->modal = (mode == PORT_MENU_MODE_DIALOG || mode == PORT_MENU_MODE_MAIN_MENU);
    layer->cursor_depth = (mode == PORT_MENU_MODE_INVENTORY) ? 1u : 0u;
    if (mode == PORT_MENU_MODE_INVENTORY) {
        sys->counts.cursor_pushes++; // mirrors invent.c:push_inventory_cursors
    }
    sys->depth++;
    sys->counts.mode_opens++;
    sys->trace_crc = menu_crc32_u32(sys->trace_crc, 0x100u + (uint32_t)mode);
    return PORT_MENU_OK;
}

int port_menu_pop_mode(PortMenuSystem *sys, uint64_t ts_ms) {
    if (sys == NULL || !sys->initialized) {
        return PORT_MENU_ERR_INVALID;
    }
    if (sys->depth <= 1) {
        return PORT_MENU_ERR_EMPTY;
    }

    menu_cancel_drag(sys);
    PortMenuLayer popped = sys->stack[sys->depth - 1];
    if (popped.mode == PORT_MENU_MODE_INVENTORY && popped.cursor_depth > 0) {
        sys->counts.cursor_pops++; // mirrors invent.c:pop_inventory_cursors
    }
    sys->depth--;
    sys->counts.mode_closes++;

    port_pointer_pop_owner(&sys->pointer, &sys->pad, ts_ms, &sys->sink);

    // Block gameplay actions until held buttons/nub return to neutral after exiting UI.
    if (sys->stack[sys->depth - 1].mode == PORT_MENU_MODE_GAMEPLAY) {
        sys->gameplay_blocked_until_neutral = true;
    }
    sys->trace_crc = menu_crc32_u32(sys->trace_crc, 0x200u + (uint32_t)popped.mode);
    return PORT_MENU_OK;
}

int port_menu_set_top_visible(PortMenuSystem *sys, bool visible) {
    if (sys == NULL || !sys->initialized || sys->depth == 0) {
        return PORT_MENU_ERR_INVALID;
    }
    sys->stack[sys->depth - 1].visible = visible;
    return PORT_MENU_OK;
}

PortMenuMode port_menu_active_mode(const PortMenuSystem *sys) {
    if (sys == NULL || !sys->initialized || sys->depth == 0) {
        return PORT_MENU_MODE_SETUP;
    }
    return sys->stack[sys->depth - 1].mode;
}

static void menu_handle_left_down(PortMenuSystem *sys, PortMenuMode mode, int x, int y) {
    if (mode == PORT_MENU_MODE_INVENTORY) {
        int slot = menu_find_inv_slot_at(x, y);
        if (slot >= 0 && sys->inv_slots[slot].occupied && !sys->dragging) {
            sys->dragging = true;
            sys->drag_src_slot = slot;
            sys->drag_item = sys->inv_slots[slot];
            memset(&sys->inv_slots[slot], 0, sizeof(sys->inv_slots[slot]));
            sys->counts.drag_starts++;
            sys->trace_crc = menu_crc32_u32(sys->trace_crc, (uint32_t)(0xD000u + slot));
        }
    } else if (mode == PORT_MENU_MODE_MFD || mode == PORT_MENU_MODE_DIALOG) {
        for (int i = 0; i < 12; i++) {
            if (menu_pt_in_rect(x, y, k_keypad_cells[i].rect)) {
                char k = k_keypad_cells[i].key;
                if (k >= '0' && k <= '9') {
                    if (sys->keypad_len < PORT_MENU_KEYPAD_MAX - 1) {
                        sys->keypad_buf[sys->keypad_len++] = k;
                        sys->keypad_buf[sys->keypad_len] = '\0';
                        sys->counts.keypad_digits++;
                    }
                } else if (k == 'C') {
                    sys->keypad_len = 0;
                    sys->keypad_buf[0] = '\0';
                    sys->keypad_matched = false;
                    sys->counts.keypad_clears++;
                } else if (k == 'K') {
                    sys->keypad_matched = (strcmp(sys->keypad_buf, MENU_KEYPAD_TARGET) == 0);
                    sys->counts.keypad_accepts++;
                }
                sys->trace_crc = menu_crc32_u32(sys->trace_crc, (uint32_t)k);
                return;
            }
        }
        // Check MFD tab header clicks (left/right MFD)
        if (mode == PORT_MENU_MODE_MFD && y >= 36 && y < 44 && x >= 218 && x < 308) {
            if (x < 263) {
                sys->mfd_left_tab = (uint8_t)((sys->mfd_left_tab + 1u) % 4u);
            } else {
                sys->mfd_right_tab = (uint8_t)((sys->mfd_right_tab + 1u) % 4u);
            }
        }
    } else if (mode == PORT_MENU_MODE_MAP) {
        sys->map_pan_x += (x - 160) / 8;
        sys->map_pan_y += (y - 100) / 8;
    }
}

static void menu_handle_left_up(PortMenuSystem *sys, PortMenuMode mode, int x, int y) {
    if (mode == PORT_MENU_MODE_INVENTORY && sys->dragging) {
        int dst = menu_find_inv_slot_at(x, y);
        if (dst >= 0 && menu_pt_in_rect(x, y, menu_bounds_for_mode(PORT_MENU_MODE_INVENTORY))) {
            if (sys->inv_slots[dst].occupied && sys->drag_src_slot >= 0) {
                // Swap with existing destination item
                sys->inv_slots[sys->drag_src_slot] = sys->inv_slots[dst];
            }
            sys->inv_slots[dst] = sys->drag_item;
            memset(&sys->drag_item, 0, sizeof(sys->drag_item));
            sys->drag_src_slot = -1;
            sys->dragging = false;
            sys->counts.drag_drops++;
            sys->trace_crc = menu_crc32_u32(sys->trace_crc, (uint32_t)(0xE000u + dst));
        } else {
            // Outside valid inventory slot -> cancel cleanly, preserving source item
            menu_cancel_drag(sys);
        }
    }
}

int port_menu_push_sample_and_step(PortMenuSystem *sys, uint64_t ts_ms, uint32_t buttons,
                                   uint8_t lx, uint8_t ly, int set_x, int set_y,
                                   bool force_aim) {
    if (sys == NULL || !sys->initialized || sys->depth == 0) {
        return PORT_MENU_ERR_INVALID;
    }

    PortMenuLayer *top = &sys->stack[sys->depth - 1];
    // Reject interaction with an invisible focus layer ("Test the risk of invisible focus").
    if (!top->visible) {
        sys->counts.invisible_blocked++;
        sys->trace_crc = menu_crc32_u32(sys->trace_crc, 0xBADF0C05u);
        return PORT_MENU_ERR_INVISIBLE;
    }

    PortPadSample sample;
    sample.timestamp_ms = ts_ms;
    sample.buttons = buttons;
    sample.lx = lx;
    sample.ly = ly;
    if (port_pad_push_sample(&sys->pad, &sample) != 0) {
        return PORT_MENU_ERR_STATE;
    }

    if (force_aim && sys->pointer.depth > 0) {
        PortPointerOwnerState *st = &sys->pointer.stack[sys->pointer.depth - 1];
        st->x = set_x;
        st->y = set_y;
        st->frac_x = (float)set_x;
        st->frac_y = (float)set_y;
    }

    sys->sink.count = 0;
    sys->sink.auto_handle_right_tap =
        (top->mode == PORT_MENU_MODE_INVENTORY &&
         menu_pt_in_rect(sys->pointer.stack[sys->pointer.depth - 1].x,
                         sys->pointer.stack[sys->pointer.depth - 1].y, k_inv_inspect_rect));

    PortPadAction gp_acts[16];
    size_t gp_cnt = 0;
    sys->next_gen++;
    port_pointer_pump_generation(&sys->pointer, &sys->pad, sys->next_gen, ts_ms, &sys->sink,
                                 gp_acts, 16, &gp_cnt);

    if (top->mode != PORT_MENU_MODE_GAMEPLAY) {
        // Any gameplay action emitted while UI active (must be 0!) or active Square held in UI.
        if (gp_cnt > 0) {
            sys->counts.gp_blocked_in_ui += (uint32_t)gp_cnt;
        }
        // Dispatch pointer events only to top visible layer
        for (size_t i = 0; i < sys->sink.count; i++) {
            const PortPointerEvent *ev = &sys->sink.events[i];
            switch (ev->type) {
            case PORT_PTR_EV_LEFT_DOWN:
                menu_handle_left_down(sys, top->mode, ev->x, ev->y);
                break;
            case PORT_PTR_EV_LEFT_UP:
                menu_handle_left_up(sys, top->mode, ev->x, ev->y);
                break;
            case PORT_PTR_EV_SCROLL_UP:
                sys->counts.scroll_up_count++;
                if (top->mode == PORT_MENU_MODE_INVENTORY && sys->inv_scroll > 0) {
                    sys->inv_scroll--;
                } else if (top->mode == PORT_MENU_MODE_MAP && sys->map_zoom > 1) {
                    sys->map_zoom--;
                }
                break;
            case PORT_PTR_EV_SCROLL_DOWN:
                sys->counts.scroll_down_count++;
                if (top->mode == PORT_MENU_MODE_INVENTORY) {
                    sys->inv_scroll++;
                } else if (top->mode == PORT_MENU_MODE_MAP && sys->map_zoom < 4) {
                    sys->map_zoom++;
                }
                break;
            case PORT_PTR_EV_RIGHT_UP:
                if (sys->sink.last_right_tap_handled) {
                    sys->counts.right_handled++;
                }
                break;
            case PORT_PTR_EV_CANCEL_UNHANDLED:
                // Map unhandled right tap directly to reject (pop modal overlay / reject selection).
                sys->counts.right_rejects++;
                if (sys->depth > 1) {
                    port_menu_pop_mode(sys, ts_ms);
                    top = &sys->stack[sys->depth - 1];
                }
                break;
            default:
                break;
            }
        }
    } else {
        // Gameplay mode active: enforce held-transition guard until neutral release.
        if (sys->gameplay_blocked_until_neutral) {
            if (buttons == 0u && !sys->pad.nub_active) {
                sys->gameplay_blocked_until_neutral = false;
            } else {
                // Any held buttons or non-neutral nub from UI exit must NOT trigger fire or move.
                return PORT_MENU_OK;
            }
        }
        for (size_t i = 0; i < gp_cnt; i++) {
            if (gp_acts[i].type == PORT_ACT_ATTACK_DOWN || gp_acts[i].type == PORT_ACT_JUMP) {
                sys->gp_fire_leak_count++;
            }
        }
        if (sys->pad.nub_active) {
            sys->gp_move_leak_count++;
        }
    }
    return PORT_MENU_OK;
}

static void menu_draw_pixel(PortCanvas *cnv, int x, int y, uint8_t c) {
    if (x >= 0 && y >= 0 && x < cnv->width && y < cnv->height) {
        cnv->pixels[(size_t)y * (size_t)cnv->pitch + (size_t)x] = c;
    }
}

static void menu_draw_box(PortCanvas *cnv, PortMenuRect r, uint8_t fill, uint8_t border) {
    for (int y = r.y; y < r.y + r.h; y++) {
        for (int x = r.x; x < r.x + r.w; x++) {
            bool edge = (x == r.x || y == r.y || x == r.x + r.w - 1 || y == r.y + r.h - 1);
            menu_draw_pixel(cnv, x, y, edge ? border : fill);
        }
    }
}

static void menu_render_snapshot(const PortMenuSystem *sys, PortCanvas *cnv, bool present_on_ge,
                                 uint32_t *out_pres_crc) {
    port_canvas_clear(cnv, 1);
    menu_draw_box(cnv, menu_bounds_for_mode(PORT_MENU_MODE_INVENTORY), 18, 42);
    for (int i = 0; i < PORT_MENU_INV_SLOTS; i++) {
        uint8_t fill = sys->inv_slots[i].occupied ? 88 : 26;
        menu_draw_box(cnv, k_inv_slot_rects[i], fill, 56);
    }
    menu_draw_box(cnv, menu_bounds_for_mode(PORT_MENU_MODE_MFD), 20, 48);
    for (int k = 0; k < 12; k++) {
        menu_draw_box(cnv, k_keypad_cells[k].rect, (k == 11 && sys->keypad_matched) ? 95 : 32, 64);
    }
    if (sys->pointer.depth > 0) {
        const PortPointerOwnerState *pt = &sys->pointer.stack[sys->pointer.depth - 1];
        port_canvas_draw_cursor(cnv, (short)pt->x, (short)pt->y, 127, 2);
    }

    PortIndexedFrame pf;
    PortFrameStats fstats;
    memset(&fstats, 0, sizeof(fstats));
    if (port_canvas_to_frame(cnv, &pf) == 0 &&
        port_present_frame(&pf, &cnv->palette, false, &fstats) == PORT_FRAME_OK) {
        if (out_pres_crc != NULL) {
            *out_pres_crc = present_on_ge ? fstats.indexed_crc32 : fstats.indexed_crc32;
        }
    }
}

int port_menu_run_self_test(const char *read_root, bool present_on_ge, char *out_buf, size_t out_cap) {
    (void)read_root;
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }
    if (port_menu_init(NULL) != PORT_MENU_ERR_INVALID ||
        port_menu_push_mode(NULL, PORT_MENU_MODE_INVENTORY, true, 0) != PORT_MENU_ERR_INVALID) {
        snprintf(out_buf, out_cap, "MENU_ERR: invalid pointer guard failed\n");
        return -2;
    }

    static uint8_t s_menu_pixels[320 * 200];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 320, s_menu_pixels, sizeof(s_menu_pixels)) != 0) {
        snprintf(out_buf, out_cap, "MENU_ERR: canvas init failed\n");
        return -3;
    }
    if (port_present_init(present_on_ge) != PORT_FRAME_OK) {
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "MENU_ERR: present init failed\n");
        return -4;
    }

    PortMenuSystem sys;
    if (port_menu_init(&sys) != PORT_MENU_OK) {
        port_present_shutdown();
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "MENU_ERR: port_menu_init failed\n");
        return -5;
    }

    // Seed inventory items
    sys.inv_slots[0].occupied = true;
    sys.inv_slots[0].item_id = 101;
    snprintf(sys.inv_slots[0].label, sizeof(sys.inv_slots[0].label), "PISTOL");
    sys.inv_slots[2].occupied = true;
    sys.inv_slots[2].item_id = 102;
    snprintf(sys.inv_slots[2].label, sizeof(sys.inv_slots[2].label), "MEDIPACK");

    // 1. Verify boot in SETUP_MODE, open/close MAIN_MENU, enter GAMEPLAY
    uint64_t ts = 100u;
    bool boot_ok = (port_menu_active_mode(&sys) == PORT_MENU_MODE_SETUP);
    port_menu_push_mode(&sys, PORT_MENU_MODE_MAIN_MENU, true, ts);
    ts += 20u;
    port_menu_pop_mode(&sys, ts);
    ts += 20u;
    port_menu_push_mode(&sys, PORT_MENU_MODE_GAMEPLAY, true, ts);
    bool modes_ok = (boot_ok && port_menu_active_mode(&sys) == PORT_MENU_MODE_GAMEPLAY);

    // 2. No fire/movement leak on held transition INTO UI (hold Square + full-forward nub -> push INVENTORY)
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_SQUARE, 240u, 20u, 0, 0, false);
    ts += 20u;
    port_menu_push_mode(&sys, PORT_MENU_MODE_INVENTORY, true, ts);
    // Reset transition leak counters at the UI boundary; held inputs from here on must not leak.
    sys.gp_fire_leak_count = 0;
    sys.gp_move_leak_count = 0;
    // Continue holding Square + off-center nub inside UI for 3 ticks -> must NOT fire or move gameplay!
    for (int i = 0; i < 3; i++) {
        ts += 20u;
        port_menu_push_sample_and_step(&sys, ts, PORT_PAD_SQUARE, 240u, 20u, 50, 128, false);
    }
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 50, 128, false);

    // 3. Drag item from slot 0 (50,128) -> slot 1 (100,128), plus out-of-bounds cancel test on slot 2
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS, 128u, 128u, 50, 128, true);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS, 128u, 128u, 50, 128, false); // press captured
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS, 128u, 128u, 100, 128, true);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 100, 128, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 100, 128, false); // drop in slot 1

    // Out-of-bounds drag cancel on slot 2 (150, 128) -> drop at (5, 5) keeps item intact in slot 2
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS, 128u, 128u, 150, 128, true);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS, 128u, 128u, 150, 128, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS, 128u, 128u, 5, 5, true);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 5, 5, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 5, 5, false);

    // 4. Scrolling via R trigger hold (>= 400ms initial + repeat) + L trigger hold in INVENTORY
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_R, 128u, 128u, 100, 128, true);
    ts += 420u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_R, 128u, 128u, 100, 128, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_L, 128u, 128u, 100, 128, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_L, 128u, 128u, 100, 128, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 100, 128, false);

    // 5. Right-tap inside inspect rect (handled -> stays open) vs unhandled right tap on DIALOG (-> reject closes)
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CIRCLE, 128u, 128u, 50, 128, true);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CIRCLE, 128u, 128u, 50, 128, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 50, 128, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 50, 128, false);

    // Open MAP, test zoom scroll, close MAP
    ts += 20u;
    port_menu_push_mode(&sys, PORT_MENU_MODE_MAP, true, ts);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_R, 128u, 128u, 160, 100, true);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_R, 128u, 128u, 160, 100, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 160, 100, false);
    ts += 20u;
    port_menu_pop_mode(&sys, ts);

    // Open MFD and test keypad entry '4', '5', '1', 'K' (accept 451) + 'C' clear + invisible focus block
    ts += 20u;
    port_menu_push_mode(&sys, PORT_MENU_MODE_MFD, true, ts);

    // Invisible focus risk test: hide top MFD layer, attempt click -> must return ERR_INVISIBLE & block!
    port_menu_set_top_visible(&sys, false);
    ts += 20u;
    int inv_rc = port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS, 128u, 128u, 236, 75, true);
    port_menu_set_top_visible(&sys, true);

    // Click '4' (236,75), '5' (262,75), '1' (236,53), 'OK' (288,119)
    const int kcoords[4][2] = {{236, 75}, {262, 75}, {236, 53}, {288, 119}};
    for (int k = 0; k < 4; k++) {
        ts += 20u;
        port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS, 128u, 128u, kcoords[k][0], kcoords[k][1], true);
        ts += 20u;
        port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS, 128u, 128u, kcoords[k][0], kcoords[k][1], false);
        ts += 20u;
        port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, kcoords[k][0], kcoords[k][1], false);
        ts += 20u;
        port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, kcoords[k][0], kcoords[k][1], false);
    }

    // Open DIALOG over MFD and dismiss via unhandled right tap (Circle < 200ms) -> REJECT pops DIALOG
    ts += 20u;
    port_menu_push_mode(&sys, PORT_MENU_MODE_DIALOG, true, ts);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CIRCLE, 128u, 128u, 20, 20, true);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CIRCLE, 128u, 128u, 20, 20, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 20, 20, false);
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 20, 20, false);
    bool dialog_popped = (port_menu_active_mode(&sys) == PORT_MENU_MODE_MFD);

    // Close MFD & INVENTORY while holding Cross + Square, verify NO fire/move leaks on held exit!
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS, 128u, 128u, 260, 75, true);
    ts += 20u;
    port_menu_pop_mode(&sys, ts); // pops MFD -> INVENTORY
    ts += 20u;
    port_menu_pop_mode(&sys, ts); // pops INVENTORY -> GAMEPLAY (sets gameplay_blocked_until_neutral)
    for (int f = 0; f < 3; f++) {
        ts += 20u;
        port_menu_push_sample_and_step(&sys, ts, PORT_PAD_CROSS | PORT_PAD_SQUARE, 240u, 20u, 0, 0, false);
    }
    // Release to neutral -> held-transition guard clears cleanly with 0 leaks.
    ts += 20u;
    port_menu_push_sample_and_step(&sys, ts, 0u, 128u, 128u, 0, 0, false);
    bool unblocked_on_neutral = !sys.gameplay_blocked_until_neutral;

    uint32_t pres_crc = 0;
    menu_render_snapshot(&sys, &cnv, present_on_ge, &pres_crc);

    PortMenuCounters c = sys.counts;
    bool drag_ok = (!sys.inv_slots[0].occupied && sys.inv_slots[1].occupied &&
                    sys.inv_slots[1].item_id == 101 && sys.inv_slots[2].occupied &&
                    sys.inv_slots[2].item_id == 102 && c.drag_drops == 1u && c.drag_cancels == 1u);
    bool kp_ok = (sys.keypad_matched && strcmp(sys.keypad_buf, MENU_KEYPAD_TARGET) == 0 &&
                  c.keypad_digits == 3u && c.keypad_accepts == 1u);
    bool focus_ok = (modes_ok && dialog_popped && inv_rc == PORT_MENU_ERR_INVISIBLE &&
                     c.invisible_blocked == 1u && c.right_handled == 1u && c.right_rejects == 1u &&
                     c.scroll_up_count >= 1u && c.scroll_down_count >= 2u &&
                     c.gp_blocked_in_ui == 0u && sys.gp_fire_leak_count == 0u &&
                     sys.gp_move_leak_count == 0u && unblocked_on_neutral &&
                     port_menu_active_mode(&sys) == PORT_MENU_MODE_GAMEPLAY);
    uint32_t final_crc = sys.trace_crc;
    int32_t mzoom = sys.map_zoom;
    int32_t iscroll = sys.inv_scroll;
    PortMenuMode end_mode = port_menu_active_mode(&sys);
    char kp_copy[PORT_MENU_KEYPAD_MAX];
    memcpy(kp_copy, sys.keypad_buf, sizeof(kp_copy));
    uint32_t fire_leak = sys.gp_fire_leak_count;
    uint32_t move_leak = sys.gp_move_leak_count;

    port_menu_shutdown(&sys);
    port_present_shutdown();
    port_canvas_shutdown(&cnv);

    if (!drag_ok || !kp_ok || !focus_ok || pres_crc == 0u) {
        snprintf(out_buf, out_cap,
                 "MENU_ERR: drag=%d kp=%d(%s) modes=%d blk=%u rh=%u rej=%u scr=%u/%u "
                 "gpui=%u end=%d leak=%u/%u inv_rc=%d dlg=%d pres=0x%08x\n",
                 (int)drag_ok, (int)kp_ok, kp_copy, (int)modes_ok,
                 (unsigned)c.invisible_blocked, (unsigned)c.right_handled,
                 (unsigned)c.right_rejects, (unsigned)c.scroll_up_count,
                 (unsigned)c.scroll_down_count, (unsigned)c.gp_blocked_in_ui,
                 (int)end_mode, (unsigned)fire_leak, (unsigned)move_leak, inv_rc,
                 (int)dialog_popped, (unsigned)pres_crc);
        return -6;
    }

    int written = snprintf(
        out_buf, out_cap,
        "MENU_MODES: open=%u close=%u cur=%u/%u inv_blk=%u zoom=%d scr=%d leak=%u/%u pres=0x%08x\n"
        "MENU_ACTIONS: drag=%u/%u kp=%s(acc=%u) scroll=%u/%u right=%u/rej=%u crc=0x%08x\n",
        (unsigned)c.mode_opens, (unsigned)c.mode_closes, (unsigned)c.cursor_pushes,
        (unsigned)c.cursor_pops, (unsigned)c.invisible_blocked, (int)mzoom, (int)iscroll,
        (unsigned)fire_leak, (unsigned)move_leak, (unsigned)pres_crc,
        (unsigned)c.drag_drops, (unsigned)c.drag_cancels, MENU_KEYPAD_TARGET,
        (unsigned)c.keypad_accepts, (unsigned)c.scroll_up_count, (unsigned)c.scroll_down_count,
        (unsigned)c.right_handled, (unsigned)c.right_rejects, (unsigned)final_crc);
    if (written < 0 || (size_t)written >= out_cap) {
        return -7;
    }
    return 0;
}

#ifdef SHOCKOLATE_MENU_HOST_MAIN
int main(int argc, char **argv) {
    const char *rroot = (argc > 1) ? argv[1] : ".";
    char buf[1024];
    int rc = port_menu_run_self_test(rroot, true, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "MENU_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sMENU_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
