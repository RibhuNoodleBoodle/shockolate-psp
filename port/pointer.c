#include "port/pointer.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int clamp_int(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void sink_emit(PortPointerSink *sink, uint64_t ts, PortPointerOwnerId owner,
                      PortPointerEventType type, int x, int y) {
    if (sink == NULL || type == PORT_PTR_EV_NONE) {
        return;
    }
    if (sink->count < PORT_PTR_EVENT_CAP) {
        sink->events[sink->count].timestamp_ms = ts;
        sink->events[sink->count].owner = owner;
        sink->events[sink->count].type = type;
        sink->events[sink->count].x = x;
        sink->events[sink->count].y = y;
        sink->count++;
    } else {
        sink->dropped++;
    }
}

void port_viewport_init(PortViewport *vp, int screen_w, int screen_h, int canvas_w, int canvas_h) {
    if (vp == NULL) {
        return;
    }
    memset(vp, 0, sizeof(*vp));
    if (screen_w <= 0) screen_w = PORT_PSP_SCREEN_W;
    if (screen_h <= 0) screen_h = PORT_PSP_SCREEN_H;
    if (canvas_w <= 0) canvas_w = 320;
    if (canvas_h <= 0) canvas_h = 200;

    vp->screen_w = screen_w;
    vp->screen_h = screen_h;
    vp->canvas_w = canvas_w;
    vp->canvas_h = canvas_h;

    float sx = (float)screen_w / (float)canvas_w;
    float sy = (float)screen_h / (float)canvas_h;
    float scale = (sx < sy) ? sx : sy;

    vp->dst_w = (int)floorf((float)canvas_w * scale + 0.5f);
    vp->dst_h = (int)floorf((float)canvas_h * scale + 0.5f);
    if (vp->dst_w < 1) vp->dst_w = 1;
    if (vp->dst_h < 1) vp->dst_h = 1;
    vp->dst_x = (screen_w - vp->dst_w) / 2;
    vp->dst_y = (screen_h - vp->dst_h) / 2;
}

void port_viewport_logical_to_screen(const PortViewport *vp, int lx, int ly, int *out_sx, int *out_sy) {
    if (vp == NULL || out_sx == NULL || out_sy == NULL) {
        return;
    }
    int clx = clamp_int(lx, 0, vp->canvas_w - 1);
    int cly = clamp_int(ly, 0, vp->canvas_h - 1);
    *out_sx = vp->dst_x + (int)floorf(((float)clx + 0.5f) * (float)vp->dst_w / (float)vp->canvas_w);
    *out_sy = vp->dst_y + (int)floorf(((float)cly + 0.5f) * (float)vp->dst_h / (float)vp->canvas_h);
}

void port_viewport_screen_to_logical(const PortViewport *vp, int sx, int sy, int *out_lx, int *out_ly) {
    if (vp == NULL || out_lx == NULL || out_ly == NULL) {
        return;
    }
    float rel_x = (float)(sx - vp->dst_x) * (float)vp->canvas_w / (float)vp->dst_w;
    float rel_y = (float)(sy - vp->dst_y) * (float)vp->canvas_h / (float)vp->dst_h;
    *out_lx = clamp_int((int)floorf(rel_x), 0, vp->canvas_w - 1);
    *out_ly = clamp_int((int)floorf(rel_y), 0, vp->canvas_h - 1);
}

int port_pointer_init(PortPointer *ptr, int canvas_w, int canvas_h) {
    if (ptr == NULL || canvas_w <= 0 || canvas_h <= 0) {
        return -1;
    }
    memset(ptr, 0, sizeof(*ptr));
    port_viewport_init(&ptr->viewport, PORT_PSP_SCREEN_W, PORT_PSP_SCREEN_H, canvas_w, canvas_h);
    ptr->depth = 1;
    ptr->stack[0].id = PORT_PTR_OWNER_GAMEPLAY;
    ptr->stack[0].pad_ctx = PORT_CTX_GAMEPLAY;
    ptr->stack[0].x = canvas_w / 2;
    ptr->stack[0].y = canvas_h / 2;
    ptr->initialized = true;
    return 0;
}

static void release_captured_to_old_owner(PortPointer *ptr, uint64_t ts, PortPointerSink *sink) {
    if (ptr->depth == 0) {
        return;
    }
    PortPointerOwnerState *cur = &ptr->stack[ptr->depth - 1];
    if (ptr->left_captured) {
        ptr->left_captured = false;
        sink_emit(sink, ts, ptr->capture_owner, PORT_PTR_EV_LEFT_UP, cur->x, cur->y);
    }
    if (ptr->mod_left_captured) {
        ptr->mod_left_captured = false;
        sink_emit(sink, ts, ptr->capture_owner, PORT_PTR_EV_MOD_LEFT_UP, cur->x, cur->y);
    }
    if (ptr->right_captured) {
        ptr->right_captured = false;
        sink_emit(sink, ts, ptr->capture_owner, PORT_PTR_EV_RIGHT_UP, cur->x, cur->y);
    }
}

int port_pointer_push_owner(PortPointer *ptr, PortPad *pad, PortPointerOwnerId owner, PortPadContext pad_ctx,
                            uint64_t timestamp_ms, PortPointerSink *sink) {
    if (ptr == NULL || !ptr->initialized || pad == NULL || ptr->depth >= PORT_PTR_MAX_OWNERS) {
        return -1;
    }

    release_captured_to_old_owner(ptr, timestamp_ms, sink);

    PortPointerOwnerState *next = &ptr->stack[ptr->depth];
    next->id = owner;
    next->pad_ctx = pad_ctx;
    next->x = ptr->viewport.canvas_w / 2;
    next->y = ptr->viewport.canvas_h / 2;
    next->frac_x = 0.0f;
    next->frac_y = 0.0f;
    ptr->depth++;

    PortPadAction cancel_acts[16];
    size_t cancel_count = 0;
    port_pad_set_context(pad, pad_ctx, timestamp_ms, cancel_acts, 16, &cancel_count);
    ptr->has_last_step_ms = true;
    ptr->last_step_ms = timestamp_ms;
    return 0;
}

int port_pointer_pop_owner(PortPointer *ptr, PortPad *pad, uint64_t timestamp_ms, PortPointerSink *sink) {
    if (ptr == NULL || !ptr->initialized || pad == NULL || ptr->depth <= 1) {
        return -1;
    }

    release_captured_to_old_owner(ptr, timestamp_ms, sink);
    ptr->depth--;
    PortPointerOwnerState *restored = &ptr->stack[ptr->depth - 1];
    restored->frac_x = 0.0f;
    restored->frac_y = 0.0f;

    PortPadAction cancel_acts[16];
    size_t cancel_count = 0;
    port_pad_set_context(pad, restored->pad_ctx, timestamp_ms, cancel_acts, 16, &cancel_count);
    ptr->has_last_step_ms = true;
    ptr->last_step_ms = timestamp_ms;
    return 0;
}

int port_pointer_pump_generation(PortPointer *ptr, PortPad *pad, uint64_t generation_id, uint64_t now_ms,
                                 PortPointerSink *sink, PortPadAction *out_gameplay_actions,
                                 size_t max_gameplay_actions, size_t *out_gameplay_count) {
    if (ptr == NULL || !ptr->initialized || pad == NULL || out_gameplay_count == NULL) {
        return -1;
    }
    *out_gameplay_count = 0;

    // Generation token guard: suppress duplicate pumps within the same frame (e.g. nested uiPoll).
    if (generation_id != 0 && generation_id == ptr->last_generation_id) {
        return 0;
    }
    ptr->last_generation_id = generation_id;

    PortPadAction pad_acts[32];
    size_t pad_count = 0;
    int rc = port_pad_step(pad, now_ms, pad_acts, 32, &pad_count);
    if (rc != 0) {
        return rc;
    }

    PortPointerOwnerState *cur = &ptr->stack[ptr->depth - 1];
    uint32_t dt_ms = 0;
    if (ptr->has_last_step_ms && now_ms > ptr->last_step_ms) {
        uint64_t raw_dt = now_ms - ptr->last_step_ms;
        dt_ms = (raw_dt > PORT_PTR_MAX_DT_MS) ? PORT_PTR_MAX_DT_MS : (uint32_t)raw_dt;
    }
    ptr->has_last_step_ms = true;
    ptr->last_step_ms = now_ms;

    // 1. Integrate pointer motion BEFORE button clicks when in UI / Minigame owner.
    if ((cur->pad_ctx == PORT_CTX_UI || cur->pad_ctx == PORT_CTX_MINIGAME) &&
        pad->nub_active && dt_ms > 0) {
        float speed = PORT_PTR_BASE_SPEED_PX_S * (pad->nub_mag * pad->nub_mag);
        if (pad->boost_active) {
            speed *= PORT_PTR_BOOST_MULT;
        }
        float dt_s = (float)dt_ms / 1000.0f;
        float mag_scale = (pad->nub_mag > 1e-6f) ? (speed * dt_s / pad->nub_mag) : 0.0f;
        cur->frac_x += pad->nub_x * mag_scale;
        cur->frac_y += pad->nub_y * mag_scale;

        int dx = (int)truncf(cur->frac_x);
        int dy = (int)truncf(cur->frac_y);
        cur->frac_x -= (float)dx;
        cur->frac_y -= (float)dy;

        int new_x = clamp_int(cur->x + dx, 0, ptr->viewport.canvas_w - 1);
        int new_y = clamp_int(cur->y + dy, 0, ptr->viewport.canvas_h - 1);
        if (new_x != cur->x || new_y != cur->y) {
            cur->x = new_x;
            cur->y = new_y;
            sink_emit(sink, now_ms, cur->id, PORT_PTR_EV_MOVE, cur->x, cur->y);
        }
    }

    // 2. Route classified actions exclusively to the active owner (no gameplay leakage in modal modes).
    for (size_t i = 0; i < pad_count; i++) {
        PortPadAction a = pad_acts[i];
        if (a.type == PORT_ACT_CANCEL_ALL) {
            release_captured_to_old_owner(ptr, a.timestamp_ms, sink);
            continue;
        }

        if (cur->pad_ctx == PORT_CTX_UI || cur->pad_ctx == PORT_CTX_MINIGAME) {
            switch (a.type) {
            case PORT_ACT_UI_LEFT_DOWN:
                ptr->left_captured = true;
                ptr->capture_owner = cur->id;
                sink_emit(sink, a.timestamp_ms, cur->id, PORT_PTR_EV_LEFT_DOWN, cur->x, cur->y);
                break;
            case PORT_ACT_UI_LEFT_UP:
                ptr->left_captured = false;
                sink_emit(sink, a.timestamp_ms, cur->id, PORT_PTR_EV_LEFT_UP, cur->x, cur->y);
                break;
            case PORT_ACT_UI_MOD_LEFT_DOWN:
                ptr->mod_left_captured = true;
                ptr->capture_owner = cur->id;
                sink_emit(sink, a.timestamp_ms, cur->id, PORT_PTR_EV_MOD_LEFT_DOWN, cur->x, cur->y);
                break;
            case PORT_ACT_UI_MOD_LEFT_UP:
                ptr->mod_left_captured = false;
                sink_emit(sink, a.timestamp_ms, cur->id, PORT_PTR_EV_MOD_LEFT_UP, cur->x, cur->y);
                break;
            case PORT_ACT_UI_RIGHT_DOWN:
                ptr->right_captured = true;
                ptr->capture_owner = cur->id;
                sink_emit(sink, a.timestamp_ms, cur->id, PORT_PTR_EV_RIGHT_DOWN, cur->x, cur->y);
                break;
            case PORT_ACT_UI_RIGHT_UP:
                ptr->right_captured = false;
                sink_emit(sink, a.timestamp_ms, cur->id, PORT_PTR_EV_RIGHT_UP, cur->x, cur->y);
                break;
            case PORT_ACT_UI_CIRCLE_TAP:
                if (sink != NULL) {
                    sink->last_right_tap_handled = sink->auto_handle_right_tap;
                    if (!sink->auto_handle_right_tap) {
                        sink_emit(sink, a.timestamp_ms, cur->id, PORT_PTR_EV_CANCEL_UNHANDLED, cur->x, cur->y);
                    }
                }
                break;
            case PORT_ACT_MINIGAME_STOP:
                sink_emit(sink, a.timestamp_ms, cur->id, PORT_PTR_EV_MINIGAME_STOP, cur->x, cur->y);
                break;
            case PORT_ACT_SCROLL_UP:
                sink_emit(sink, a.timestamp_ms, cur->id, PORT_PTR_EV_SCROLL_UP, cur->x, cur->y);
                break;
            case PORT_ACT_SCROLL_DOWN:
                sink_emit(sink, a.timestamp_ms, cur->id, PORT_PTR_EV_SCROLL_DOWN, cur->x, cur->y);
                break;
            default:
                // Only menu/inventory/cutscene non-world system actions pass if needed
                if (a.type == PORT_ACT_MAIN_MENU || a.type == PORT_ACT_CLOSE_INVENTORY) {
                    if (out_gameplay_actions != NULL && *out_gameplay_count < max_gameplay_actions) {
                        out_gameplay_actions[*out_gameplay_count] = a;
                    }
                    (*out_gameplay_count)++;
                }
                break;
            }
        } else if (cur->pad_ctx == PORT_CTX_GAMEPLAY) {
            if (out_gameplay_actions != NULL && *out_gameplay_count < max_gameplay_actions) {
                out_gameplay_actions[*out_gameplay_count] = a;
            }
            (*out_gameplay_count)++;
        }
    }

    return 0;
}

int port_pointer_run_self_test(char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap == 0) {
        return -1;
    }

    PortPad pad;
    PortPointer ptr;
    PortPointerSink sink;
    memset(&sink, 0, sizeof(sink));
    port_pad_init(&pad, NULL);
    port_pointer_init(&ptr, 320, 200);

    // 1. Shared viewport corners (320x200 -> 480x272 centered bars)
    int sx0 = -1, sy0 = -1, sx1 = -1, sy1 = -1;
    int lx0 = -1, ly0 = -1, lx1 = -1, ly1 = -1;
    port_viewport_logical_to_screen(&ptr.viewport, 0, 0, &sx0, &sy0);
    port_viewport_logical_to_screen(&ptr.viewport, 319, 199, &sx1, &sy1);
    port_viewport_screen_to_logical(&ptr.viewport, sx0, sy0, &lx0, &ly0);
    port_viewport_screen_to_logical(&ptr.viewport, sx1, sy1, &lx1, &ly1);
    if (lx0 != 0 || ly0 != 0 || lx1 != 319 || ly1 != 199) {
        snprintf(out_buf, out_cap, "PTR_ERR: viewport roundtrip (%d,%d)->(%d,%d)\n", lx0, ly0, lx1, ly1);
        return -2;
    }

    // 2. Push UI owner (Setup), short tap Cross (missed-tap risk) + held drag to bottom-right corner
    port_pointer_push_owner(&ptr, &pad, PORT_PTR_OWNER_SETUP, PORT_CTX_UI, 100, &sink);
    PortPadAction gp_acts[16];
    size_t gp_count = 0;

    // Short 15ms Cross tap + full right-down nub drag across multiple steps
    PortPadSample s1 = {120, PORT_PAD_CROSS, 255, 255};
    PortPadSample s2 = {135, 0, 255, 255};
    port_pad_push_sample(&pad, &s1);
    port_pointer_pump_generation(&ptr, &pad, 1, 136, &sink, gp_acts, 16, &gp_count);
    // Duplicate pump with same generation_id=1 must produce zero extra events
    size_t prev_cnt = sink.count;
    port_pointer_pump_generation(&ptr, &pad, 1, 136, &sink, gp_acts, 16, &gp_count);
    bool dup_gen_ok = (sink.count == prev_cnt);

    port_pad_push_sample(&pad, &s2);
    for (uint64_t t = 160; t <= 1200; t += 40) {
        port_pointer_pump_generation(&ptr, &pad, t, t, &sink, gp_acts, 16, &gp_count);
        if (gp_count != 0) {
            snprintf(out_buf, out_cap, "PTR_ERR: gameplay leakage in UI (%zu)\n", gp_count);
            return -3;
        }
    }
    int br_x = ptr.stack[ptr.depth - 1].x;
    int br_y = ptr.stack[ptr.depth - 1].y;

    // Move to top-left corner (0,0) with drift/clamp
    PortPadSample s3 = {1220, PORT_PAD_CROSS, 0, 0};
    port_pad_push_sample(&pad, &s3);
    for (uint64_t t = 1240; t <= 2600; t += 40) {
        port_pointer_pump_generation(&ptr, &pad, t, t, &sink, gp_acts, 16, &gp_count);
    }
    int tl_x = ptr.stack[ptr.depth - 1].x;
    int tl_y = ptr.stack[ptr.depth - 1].y;

    // 3. Nested switch mid-drag (push MFD while Cross held) -> must release LEFT_UP to SETUP owner
    size_t pre_push_cnt = sink.count;
    port_pointer_push_owner(&ptr, &pad, PORT_PTR_OWNER_MFD, PORT_CTX_UI, 2620, &sink);
    bool nested_rel_ok = (sink.count > pre_push_cnt &&
                          sink.events[pre_push_cnt].type == PORT_PTR_EV_LEFT_UP &&
                          sink.events[pre_push_cnt].owner == PORT_PTR_OWNER_SETUP);

    // Pop MFD back to SETUP -> restores SETUP coords (0,0)
    port_pointer_pop_owner(&ptr, &pad, 2640, &sink);
    bool pop_restore_ok = (ptr.stack[ptr.depth - 1].id == PORT_PTR_OWNER_SETUP &&
                           ptr.stack[ptr.depth - 1].x == 0 && ptr.stack[ptr.depth - 1].y == 0);

    // Pop back to GAMEPLAY
    port_pointer_pop_owner(&ptr, &pad, 2660, &sink);
    bool back_gp_ok = (ptr.depth == 1 && ptr.stack[0].id == PORT_PTR_OWNER_GAMEPLAY);

    if (br_x != 319 || br_y != 199 || tl_x != 0 || tl_y != 0 ||
        !dup_gen_ok || !nested_rel_ok || !pop_restore_ok || !back_gp_ok) {
        snprintf(out_buf, out_cap,
                 "PTR_ERR: br=(%d,%d) tl=(%d,%d) dup=%d nrel=%d pop=%d gp=%d\n",
                 br_x, br_y, tl_x, tl_y, (int)dup_gen_ok, (int)nested_rel_ok,
                 (int)pop_restore_ok, (int)back_gp_ok);
        return -4;
    }

    int written = snprintf(out_buf, out_cap,
                           "PTR_VP: dst=(%d,%d,%dx%d) corners=(%d,%d)->(%d,%d)\n"
                           "PTR_STATE: br=(%d,%d) tl=(%d,%d) ev=%zu dup=%d nrel=%d pop=%d gp=%d\n",
                           ptr.viewport.dst_x, ptr.viewport.dst_y, ptr.viewport.dst_w, ptr.viewport.dst_h,
                           sx0, sy0, sx1, sy1, br_x, br_y, tl_x, tl_y, sink.count,
                           (int)dup_gen_ok, (int)nested_rel_ok, (int)pop_restore_ok, (int)back_gp_ok);
    if (written < 0 || (size_t)written >= out_cap) {
        return -5;
    }
    return 0;
}
