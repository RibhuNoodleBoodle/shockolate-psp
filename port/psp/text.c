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

#define PORT_TEXT_OK 0
#define PORT_TEXT_ERR_INVALID -1
#define PORT_TEXT_ERR_STATE -2
#define PORT_TEXT_ERR_CLOSED -3
#define PORT_TEXT_ERR_OVERFLOW -4

#define PORT_TEXT_MAX_CAP 64
#define PORT_TEXT_PLAYER_CAP 20   // sizeof(player_struct.name)
#define PORT_TEXT_SAVELOAD_CAP 30 // sizeof(saveload_string)

typedef struct TextKeyCell {
    int x;
    int y;
    int w;
    int h;
    char ch;   // printable char or 0 for special key
    uint8_t op; // 0=char, 1=BSP, 2=OK, 3=CNL
} TextKeyCell;

// Pointer character grid: 4x10 alphanumeric/punctuation rows + 4 action keys
static const TextKeyCell k_text_grid[44] = {
    {36, 64, 22, 14, 'A', 0},  {61, 64, 22, 14, 'B', 0},  {86, 64, 22, 14, 'C', 0},
    {111, 64, 22, 14, 'D', 0}, {136, 64, 22, 14, 'E', 0}, {161, 64, 22, 14, 'F', 0},
    {186, 64, 22, 14, 'G', 0}, {211, 64, 22, 14, 'H', 0}, {236, 64, 22, 14, 'I', 0},
    {261, 64, 22, 14, 'J', 0},

    {36, 82, 22, 14, 'K', 0},  {61, 82, 22, 14, 'L', 0},  {86, 82, 22, 14, 'M', 0},
    {111, 82, 22, 14, 'N', 0}, {136, 82, 22, 14, 'O', 0}, {161, 82, 22, 14, 'P', 0},
    {186, 82, 22, 14, 'Q', 0}, {211, 82, 22, 14, 'R', 0}, {236, 82, 22, 14, 'S', 0},
    {261, 82, 22, 14, 'T', 0},

    {36, 100, 22, 14, 'U', 0},  {61, 100, 22, 14, 'V', 0},  {86, 100, 22, 14, 'W', 0},
    {111, 100, 22, 14, 'X', 0}, {136, 100, 22, 14, 'Y', 0}, {161, 100, 22, 14, 'Z', 0},
    {186, 100, 22, 14, '0', 0}, {211, 100, 22, 14, '1', 0}, {236, 100, 22, 14, '2', 0},
    {261, 100, 22, 14, '3', 0},

    {36, 118, 22, 14, '4', 0},  {61, 118, 22, 14, '5', 0},  {86, 118, 22, 14, '6', 0},
    {111, 118, 22, 14, '7', 0}, {136, 118, 22, 14, '8', 0}, {161, 118, 22, 14, '9', 0},
    {186, 118, 22, 14, '_', 0}, {211, 118, 22, 14, '-', 0}, {236, 118, 22, 14, '.', 0},
    {261, 118, 22, 14, '/', 0},

    {36, 138, 56, 16, ' ', 0},  // SPC
    {98, 138, 56, 16, 0, 1},    // BSP
    {166, 138, 56, 16, 0, 2},   // OK
    {228, 138, 55, 16, 0, 3},   // CNL
};

typedef struct PortTextSession {
    bool initialized;
    bool open;
    bool accepted;
    bool cancelled;

    char *target_buf;
    size_t cap;
    size_t len;
    char edit_buf[PORT_TEXT_MAX_CAP];
    char backup_buf[PORT_TEXT_MAX_CAP];

    PortPad pad;
    PortPointer pointer;
    PortPointerSink sink;
    uint64_t next_gen;

    uint32_t chars_entered;
    uint32_t backspaces;
    uint32_t overflow_blocked;
    uint32_t right_handled;
    uint32_t right_cancels;
    uint32_t trace_crc;
} PortTextSession;

static uint32_t txt_crc32_u32(uint32_t crc, uint32_t v) {
    crc ^= v;
    for (int i = 0; i < 8; i++) {
        uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
        crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
    return crc;
}

static int txt_init_session(PortTextSession *tses) {
    if (tses == NULL) {
        return PORT_TEXT_ERR_INVALID;
    }
    memset(tses, 0, sizeof(*tses));
    PortPadConfig pcfg = port_pad_default_config();
    if (port_pad_init(&tses->pad, &pcfg) != 0) {
        return PORT_TEXT_ERR_STATE;
    }
    if (port_pointer_init(&tses->pointer, 320, 200) != 0) {
        return PORT_TEXT_ERR_STATE;
    }
    tses->trace_crc = 0x7E57B001u;
    tses->initialized = true;
    return PORT_TEXT_OK;
}

static size_t txt_strnlen(const char *s, size_t maxlen) {
    size_t n = 0;
    while (n < maxlen && s[n] != '\0') {
        n++;
    }
    return n;
}

static int txt_open(PortTextSession *tses, char *target_buf, size_t cap, uint64_t ts_ms) {
    if (tses == NULL || !tses->initialized || target_buf == NULL || cap < 2u ||
        cap > PORT_TEXT_MAX_CAP) {
        return PORT_TEXT_ERR_INVALID;
    }
    size_t orig_len = txt_strnlen(target_buf, cap - 1u);
    memset(tses->edit_buf, 0, sizeof(tses->edit_buf));
    memset(tses->backup_buf, 0, sizeof(tses->backup_buf));
    memcpy(tses->edit_buf, target_buf, orig_len);
    memcpy(tses->backup_buf, target_buf, orig_len);
    tses->target_buf = target_buf;
    tses->cap = cap;
    tses->len = orig_len;
    tses->open = true;
    tses->accepted = false;
    tses->cancelled = false;
    port_pad_reset(&tses->pad);
    port_pointer_push_owner(&tses->pointer, &tses->pad, PORT_PTR_OWNER_DIALOG, PORT_CTX_UI, ts_ms,
                            &tses->sink);
    return PORT_TEXT_OK;
}

static int txt_append_char(PortTextSession *tses, char ch) {
    if (tses == NULL || !tses->open) {
        return PORT_TEXT_ERR_CLOSED;
    }
    if ((unsigned char)ch < 0x20u || (unsigned char)ch > 0x7Eu) {
        return PORT_TEXT_ERR_INVALID;
    }
    if (tses->len + 1u >= tses->cap) {
        tses->overflow_blocked++;
        tses->edit_buf[tses->cap - 1u] = '\0';
        tses->trace_crc = txt_crc32_u32(tses->trace_crc, 0xBAD0F10Du);
        return PORT_TEXT_ERR_OVERFLOW;
    }
    tses->edit_buf[tses->len++] = ch;
    tses->edit_buf[tses->len] = '\0';
    tses->chars_entered++;
    tses->trace_crc = txt_crc32_u32(tses->trace_crc, (uint32_t)ch);
    return PORT_TEXT_OK;
}

static void txt_backspace(PortTextSession *tses) {
    if (tses != NULL && tses->open && tses->len > 0u) {
        tses->len--;
        tses->edit_buf[tses->len] = '\0';
        tses->backspaces++;
        tses->trace_crc = txt_crc32_u32(tses->trace_crc, 0x08u);
    }
}

static void txt_accept(PortTextSession *tses, uint64_t ts_ms) {
    if (tses == NULL || !tses->open) {
        return;
    }
    size_t copy_len = (tses->len < tses->cap) ? tses->len : (tses->cap - 1u);
    memcpy(tses->target_buf, tses->edit_buf, copy_len);
    tses->target_buf[copy_len] = '\0';
    tses->open = false;
    tses->accepted = true;
    tses->cancelled = false;
    if (tses->pointer.depth > 0) {
        port_pointer_pop_owner(&tses->pointer, &tses->pad, ts_ms, &tses->sink);
    }
    tses->trace_crc = txt_crc32_u32(tses->trace_crc, 0x0ACCE97u);
}

static void txt_cancel(PortTextSession *tses, uint64_t ts_ms) {
    if (tses == NULL || !tses->open) {
        return;
    }
    size_t restore_len = txt_strnlen(tses->backup_buf, tses->cap - 1u);
    memcpy(tses->target_buf, tses->backup_buf, restore_len);
    tses->target_buf[restore_len] = '\0';
    tses->open = false;
    tses->accepted = false;
    tses->cancelled = true;
    if (tses->pointer.depth > 0) {
        port_pointer_pop_owner(&tses->pointer, &tses->pad, ts_ms, &tses->sink);
    }
    tses->trace_crc = txt_crc32_u32(tses->trace_crc, 0xCA0CE100u);
}

static int txt_find_cell(int x, int y) {
    for (int i = 0; i < (int)(sizeof(k_text_grid) / sizeof(k_text_grid[0])); i++) {
        const TextKeyCell *c = &k_text_grid[i];
        if (x >= c->x && y >= c->y && x < (c->x + c->w) && y < (c->y + c->h)) {
            return i;
        }
    }
    return -1;
}

static int txt_step(PortTextSession *tses, uint64_t ts_ms, uint32_t buttons, int px, int py,
                    bool force_aim) {
    if (tses == NULL || !tses->initialized || !tses->open) {
        return PORT_TEXT_ERR_CLOSED;
    }
    PortPadSample sample;
    sample.timestamp_ms = ts_ms;
    sample.buttons = buttons;
    sample.lx = 128u;
    sample.ly = 128u;
    if (port_pad_push_sample(&tses->pad, &sample) != 0) {
        return PORT_TEXT_ERR_STATE;
    }
    if (force_aim && tses->pointer.depth > 0) {
        PortPointerOwnerState *st = &tses->pointer.stack[tses->pointer.depth - 1];
        st->x = px;
        st->y = py;
        st->frac_x = (float)px;
        st->frac_y = (float)py;
    }

    // Right-click conflict guard: Circle inside the key grid acts as safe handled backspace
    // without dismissing the modal keyboard; unhandled Circle outside grid cancels & restores backup.
    int cur_x = (tses->pointer.depth > 0) ? tses->pointer.stack[tses->pointer.depth - 1].x : px;
    int cur_y = (tses->pointer.depth > 0) ? tses->pointer.stack[tses->pointer.depth - 1].y : py;
    tses->sink.count = 0;
    tses->sink.auto_handle_right_tap = (cur_x >= 32 && cur_x < 288 && cur_y >= 60 && cur_y < 158);

    PortPadAction gp_acts[16];
    size_t gp_cnt = 0;
    tses->next_gen++;
    port_pointer_pump_generation(&tses->pointer, &tses->pad, tses->next_gen, ts_ms, &tses->sink,
                                 gp_acts, 16, &gp_cnt);

    for (size_t i = 0; i < tses->sink.count; i++) {
        const PortPointerEvent *ev = &tses->sink.events[i];
        if (ev->type == PORT_PTR_EV_LEFT_DOWN || ev->type == PORT_PTR_EV_MOD_LEFT_DOWN) {
            int idx = txt_find_cell(ev->x, ev->y);
            if (idx >= 0) {
                const TextKeyCell *c = &k_text_grid[idx];
                if (c->op == 0) {
                    (void)txt_append_char(tses, c->ch);
                } else if (c->op == 1) {
                    txt_backspace(tses);
                } else if (c->op == 2) {
                    txt_accept(tses, ts_ms);
                    break;
                } else if (c->op == 3) {
                    txt_cancel(tses, ts_ms);
                    break;
                }
            }
        } else if (ev->type == PORT_PTR_EV_RIGHT_UP && tses->sink.last_right_tap_handled) {
            tses->right_handled++;
            txt_backspace(tses);
        } else if (ev->type == PORT_PTR_EV_CANCEL_UNHANDLED) {
            tses->right_cancels++;
            txt_cancel(tses, ts_ms);
            break;
        }
    }
    return PORT_TEXT_OK;
}

static void txt_click_xy(PortTextSession *tses, uint64_t *ts, uint32_t btn, int x, int y) {
    *ts += 20u;
    txt_step(tses, *ts, btn, x, y, true);
    *ts += 20u;
    txt_step(tses, *ts, btn, x, y, false);
    *ts += 20u;
    txt_step(tses, *ts, 0u, x, y, false);
    *ts += 20u;
    txt_step(tses, *ts, 0u, x, y, false);
}

static bool txt_find_char_center(char ch, int *out_x, int *out_y) {
    for (int i = 0; i < (int)(sizeof(k_text_grid) / sizeof(k_text_grid[0])); i++) {
        if (k_text_grid[i].op == 0 && k_text_grid[i].ch == ch) {
            *out_x = k_text_grid[i].x + k_text_grid[i].w / 2;
            *out_y = k_text_grid[i].y + k_text_grid[i].h / 2;
            return true;
        }
    }
    return false;
}

static void txt_click_str(PortTextSession *tses, uint64_t *ts, const char *s) {
    for (size_t i = 0; s[i] != '\0'; i++) {
        int x = 0, y = 0;
        if (txt_find_char_center(s[i], &x, &y)) {
            txt_click_xy(tses, ts, PORT_PAD_CROSS, x, y);
        }
    }
}

static void txt_render_snapshot(const PortTextSession *tses, PortCanvas *cnv, bool present_on_ge,
                                uint32_t *out_crc) {
    port_canvas_clear(cnv, 1);
    // Input text field frame + typed text preview
    port_canvas_draw_rect(cnv, 32, 34, 288, 54, 24);
    grs_font *font = port_canvas_create_synth_font();
    if (font != NULL) {
        port_canvas_draw_text_bounded(cnv, font, tses->edit_buf, 38, 40, 34, 36, 284, 52, 127);
        port_canvas_destroy_synth_font(font);
    }

    for (size_t i = 0; i < sizeof(k_text_grid) / sizeof(k_text_grid[0]); i++) {
        const TextKeyCell *c = &k_text_grid[i];
        uint8_t col = (c->op == 2) ? 95 : ((c->op == 3) ? 64 : 40);
        port_canvas_draw_rect(cnv, (short)c->x, (short)c->y, (short)(c->x + c->w),
                              (short)(c->y + c->h), col);
    }
    if (tses->pointer.depth > 0) {
        const PortPointerOwnerState *pt = &tses->pointer.stack[tses->pointer.depth - 1];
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

int port_text_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }

    char dummy[8] = "OK";
    if (txt_init_session(NULL) != PORT_TEXT_ERR_INVALID ||
        txt_open(NULL, dummy, sizeof(dummy), 0) != PORT_TEXT_ERR_INVALID ||
        txt_append_char(NULL, 'A') != PORT_TEXT_ERR_CLOSED) {
        snprintf(out_buf, out_cap, "TEXT_ERR: invalid guard failed\n");
        return -2;
    }

    static uint8_t s_txt_pixels[320 * 200];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 320, s_txt_pixels, sizeof(s_txt_pixels)) != 0) {
        snprintf(out_buf, out_cap, "TEXT_ERR: canvas init failed\n");
        return -3;
    }
    if (port_present_init(present_on_ge) != PORT_FRAME_OK) {
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "TEXT_ERR: present init failed\n");
        return -4;
    }

    PortTextSession tses;
    if (txt_init_session(&tses) != PORT_TEXT_OK) {
        port_present_shutdown();
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "TEXT_ERR: session init failed\n");
        return -5;
    }

    // Verify oversized capacity guard & control-char rejection
    char guard_buf[4] = "A";
    bool bad_cap_guard = (txt_open(&tses, guard_buf, 1u, 0) == PORT_TEXT_ERR_INVALID);

    // 1. Enter full-length player name into player_struct.name[20] (max 19 chars), block overflow + accept
    uint64_t ts = 100u;
    char player_name[PORT_TEXT_PLAYER_CAP];
    memset(player_name, 0, sizeof(player_name));
    snprintf(player_name, sizeof(player_name), "AB");
    txt_open(&tses, player_name, sizeof(player_name), ts);
    // Test backspace via right-click inside grid (handled without cancelling) and via BSP button
    txt_click_xy(&tses, &ts, PORT_PAD_CIRCLE, 120, 106); // handled right tap inside grid -> 'A'
    txt_click_xy(&tses, &ts, PORT_PAD_CROSS, 120, 146);  // BSP button -> ""
    bool bad_ctl_guard = (txt_append_char(&tses, '\n') == PORT_TEXT_ERR_INVALID);

    // Enter exact 19 chars + 2 extra overflow chars ("CITADEL_HACKER_1994" + "XY")
    txt_click_str(&tses, &ts, "CITADEL_HACKER_1994XY");
    bool name_full_ok = (tses.len == 19u && strcmp(tses.edit_buf, "CITADEL_HACKER_1994") == 0 &&
                         tses.overflow_blocked == 2u);

    uint32_t pres_crc = 0;
    txt_render_snapshot(&tses, &cnv, present_on_ge, &pres_crc);

    // Accept via OK button (194, 146)
    txt_click_xy(&tses, &ts, PORT_PAD_CROSS, 194, 146);
    bool accept_ok = (tses.accepted && !tses.open && strcmp(player_name, "CITADEL_HACKER_1994") == 0);

    // 2. Edit saveload_string[30] (max 29 chars): fill to 29 + overflow attempt + cancel via unhandled right tap!
    char saveload_buf[PORT_TEXT_SAVELOAD_CAP];
    snprintf(saveload_buf, sizeof(saveload_buf), "LVL1_SAFE_SAVE");
    txt_open(&tses, saveload_buf, sizeof(saveload_buf), ts);
    for (int b = 0; b < 14; b++) {
        txt_click_xy(&tses, &ts, PORT_PAD_CROSS, 120, 146); // clear all 14 chars via BSP
    }
    txt_click_str(&tses, &ts, "RESEARCH_DECK_REACTOR_2072_V9ZZ");
    bool save_full_ok =
        (tses.len == 29u && strcmp(tses.edit_buf, "RESEARCH_DECK_REACTOR_2072_V9") == 0 &&
         tses.overflow_blocked == 4u);

    // Cancel via unhandled right-tap outside grid (10, 10) -> must restore "LVL1_SAFE_SAVE"
    txt_click_xy(&tses, &ts, PORT_PAD_CIRCLE, 10, 10);
    bool cancel_rtap_ok =
        (tses.cancelled && !tses.open && strcmp(saveload_buf, "LVL1_SAFE_SAVE") == 0 &&
         tses.right_handled == 1u && tses.right_cancels == 1u);

    // 3. Cancel via CNL button (255, 146) on a fresh edit -> must also preserve backup intact
    txt_open(&tses, player_name, sizeof(player_name), ts);
    txt_click_xy(&tses, &ts, PORT_PAD_CROSS, 120, 146); // BSP one char off -> "CITADEL_HACKER_199"
    txt_click_xy(&tses, &ts, PORT_PAD_CROSS, 255, 146); // CNL button
    bool cancel_btn_ok =
        (tses.cancelled && !tses.open && strcmp(player_name, "CITADEL_HACKER_1994") == 0);

    uint32_t ovf = tses.overflow_blocked;
    uint32_t rh = tses.right_handled;
    uint32_t rc = tses.right_cancels;
    uint32_t ch = tses.chars_entered;
    uint32_t bs = tses.backspaces;
    uint32_t crc = tses.trace_crc;

    port_present_shutdown();
    port_canvas_shutdown(&cnv);

    if (!bad_cap_guard || !bad_ctl_guard || !name_full_ok || !accept_ok || !save_full_ok ||
        !cancel_rtap_ok || !cancel_btn_ok || pres_crc == 0u) {
        snprintf(out_buf, out_cap,
                 "TEXT_ERR: cap=%d ctl=%d nf=%d acc=%d sf=%d cr=%d cb=%d ovf=%u rh=%u rc=%u "
                 "name=%s save=%s\n",
                 (int)bad_cap_guard, (int)bad_ctl_guard, (int)name_full_ok, (int)accept_ok,
                 (int)save_full_ok, (int)cancel_rtap_ok, (int)cancel_btn_ok, (unsigned)ovf,
                 (unsigned)rh, (unsigned)rc, player_name, saveload_buf);
        return -6;
    }

    int w = snprintf(
        out_buf, out_cap,
        "TEXT_FIELDS: name=%s(%u/%u) save=%s(%u/%u) ovf=%u chars=%u bsp=%u right=%u/%u "
        "pres=0x%08x crc=0x%08x\n",
        player_name, (unsigned)strlen(player_name), (unsigned)(PORT_TEXT_PLAYER_CAP - 1u),
        saveload_buf, (unsigned)strlen(saveload_buf), (unsigned)(PORT_TEXT_SAVELOAD_CAP - 1u),
        (unsigned)ovf, (unsigned)ch, (unsigned)bs, (unsigned)rh, (unsigned)rc, (unsigned)pres_crc,
        (unsigned)crc);
    if (w < 0 || (size_t)w >= out_cap) {
        return -7;
    }
    return 0;
}

#ifdef SHOCKOLATE_M20_HOST_MAIN
extern int port_minigame_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap);

int main(void) {
    char mg_buf[1024];
    char txt_buf[1024];
    int mg_rc = port_minigame_run_self_test(true, mg_buf, sizeof(mg_buf));
    int txt_rc = port_text_run_self_test(true, txt_buf, sizeof(txt_buf));
    if (mg_rc != 0 || txt_rc != 0) {
        fprintf(stderr, "MINIGAME_TEST: %s (%d)\n%sTEXT_TEST: %s (%d)\n%s",
                mg_rc == 0 ? "PASS" : "FAIL", mg_rc, mg_buf, txt_rc == 0 ? "PASS" : "FAIL",
                txt_rc, txt_buf);
        return 1;
    }
    printf("%sMINIGAME_TEST: PASS (0)\n%sTEXT_TEST: PASS (0)\n", mg_buf, txt_buf);
    return 0;
}
#endif
