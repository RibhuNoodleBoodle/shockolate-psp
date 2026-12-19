#include "port/psp/canvas.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif

// Globals required by Shockolate's 2D_LIB (MacDev.c & bitmap.c).
intptr_t *gScreenAddress = NULL;
int32_t gScreenRowbytes = 0;

static PortPalette256 *g_active_palette = NULL;

void SetSDLPalette(int index, int count, uchar *pal) {
    if (g_active_palette != NULL && pal != NULL) {
        port_palette_set_rgb(g_active_palette, index, count, (const uint8_t *)pal,
                             g_active_palette->use_cutscene_palette);
    }
}

static bool g_2d_system_inited = false;

int port_canvas_init(PortCanvas *cnv, int width, int height, int pitch, uint8_t *backing_buf,
                     size_t backing_bytes) {
    if (cnv == NULL || backing_buf == NULL || width <= 0 || height <= 0 || pitch < width ||
        width > PORT_FRAME_MAX_W || height > PORT_FRAME_MAX_H || pitch > PORT_FRAME_MAX_PITCH) {
        return -1;
    }
    if (backing_bytes < (size_t)pitch * (size_t)height) {
        return -2;
    }

    memset(cnv, 0, sizeof(*cnv));
    cnv->width = width;
    cnv->height = height;
    cnv->pitch = pitch;
    cnv->pixels = backing_buf;
    memset(cnv->pixels, 0, (size_t)pitch * (size_t)height);

    // Bind Shockolate 2D device globals before gr_init/gr_set_mode.
    gScreenAddress = (intptr_t *)cnv->pixels;
    gScreenRowbytes = cnv->pitch;
    g_active_palette = &cnv->palette;

    if (!g_2d_system_inited) {
        if (gr_init() != 0) {
            g_active_palette = NULL;
            return -3;
        }
        g_2d_system_inited = true;
    }
    gr_set_mode(GRM_320x200x8, TRUE);

    gr_init_canvas(&cnv->canvas, cnv->pixels, BMT_DEVICE, (short)width, (short)height);
    cnv->canvas.bm.row = (ushort)pitch;
    gr_set_canvas(&cnv->canvas);
    gr_set_cliprect(0, 0, (short)width, (short)height);

    cnv->frame_gen = 1u;
    cnv->initialized = true;
    return 0;
}

void port_canvas_shutdown(PortCanvas *cnv) {
    if (cnv == NULL || !cnv->initialized) {
        return;
    }
    if (g_active_palette == &cnv->palette) {
        g_active_palette = NULL;
    }
    if (grd_canvas == &cnv->canvas) {
        grd_canvas = NULL;
    }
    memset(cnv, 0, sizeof(*cnv));
}

void port_canvas_set_palette(PortCanvas *cnv, int index, int count, const uint8_t *rgb,
                             bool use_cutscene_palette) {
    if (cnv == NULL || !cnv->initialized || rgb == NULL) {
        return;
    }
    port_palette_set_rgb(&cnv->palette, index, count, rgb, use_cutscene_palette);
}

static void bind_canvas(PortCanvas *cnv) {
    gScreenAddress = (intptr_t *)cnv->pixels;
    gScreenRowbytes = cnv->pitch;
    g_active_palette = &cnv->palette;
    gr_set_canvas(&cnv->canvas);
}

void port_canvas_clear(PortCanvas *cnv, uint8_t color_idx) {
    if (cnv == NULL || !cnv->initialized) {
        return;
    }
    bind_canvas(cnv);
    gr_set_cliprect(0, 0, (short)cnv->width, (short)cnv->height);
    gr_clear((long)color_idx);
    cnv->frame_gen++;
}

void port_canvas_draw_rect(PortCanvas *cnv, short left, short top, short right, short bot, uint8_t color_idx) {
    if (cnv == NULL || !cnv->initialized) {
        return;
    }
    bind_canvas(cnv);
    gr_set_cliprect(0, 0, (short)cnv->width, (short)cnv->height);
    gr_set_fcolor((long)color_idx);
    gr_rect(left, top, right, bot);
    cnv->frame_gen++;
}

void port_canvas_draw_text_bounded(PortCanvas *cnv, grs_font *font, const char *text, short x, short y,
                                   short clip_l, short clip_t, short clip_r, short clip_b,
                                   uint8_t fg_color) {
    if (cnv == NULL || !cnv->initialized || font == NULL || text == NULL) {
        return;
    }

    // Sanitize bounded string and map missing/localized bytes onto a visible fallback glyph ('?').
    char safe[PORT_CANVAS_TEXT_MAX];
    size_t len = 0;
    const unsigned char *src = (const unsigned char *)text;
    char fallback_ch = (font->min <= '?' && '?' <= font->max) ? '?' : (char)font->min;

    while (*src != '\0' && len + 1 < sizeof(safe)) {
        unsigned char ch = *src++;
        if (ch == '\n' || ch == '\r') {
            safe[len++] = '\n';
        } else if (ch < (unsigned char)font->min || ch > (unsigned char)font->max) {
            safe[len++] = fallback_ch;
        } else {
            safe[len++] = (char)ch;
        }
    }
    safe[len] = '\0';

    if (clip_l < 0) clip_l = 0;
    if (clip_t < 0) clip_t = 0;
    if (clip_r > cnv->width) clip_r = (short)cnv->width;
    if (clip_b > cnv->height) clip_b = (short)cnv->height;
    if (clip_l >= clip_r || clip_t >= clip_b) {
        return;
    }

    bind_canvas(cnv);
    gr_set_font(font);
    gr_set_fcolor((long)fg_color);
    gr_set_cliprect(clip_l, clip_t, clip_r, clip_b);
    gr_string(safe, x, y);
    gr_set_cliprect(0, 0, (short)cnv->width, (short)cnv->height);
    cnv->frame_gen++;
}

void port_canvas_draw_cursor(PortCanvas *cnv, short x, short y, uint8_t fg_color, uint8_t outline_color) {
    if (cnv == NULL || !cnv->initialized) {
        return;
    }
    bind_canvas(cnv);
    gr_set_cliprect(0, 0, (short)cnv->width, (short)cnv->height);
    // Crisp clipped crosshair cursor with 1px dark outline and inner bright cross
    gr_set_fcolor((long)outline_color);
    gr_rect((short)(x - 4), (short)(y - 1), (short)(x + 5), (short)(y + 2));
    gr_rect((short)(x - 1), (short)(y - 4), (short)(x + 2), (short)(y + 5));
    gr_set_fcolor((long)fg_color);
    gr_rect((short)(x - 3), y, (short)(x + 4), (short)(y + 1));
    gr_rect(x, (short)(y - 3), (short)(x + 1), (short)(y + 4));
    cnv->frame_gen++;
}

int port_canvas_to_frame(const PortCanvas *cnv, PortIndexedFrame *out_frame) {
    if (cnv == NULL || !cnv->initialized || out_frame == NULL) {
        return -1;
    }
    out_frame->pixels = cnv->pixels;
    out_frame->width = cnv->width;
    out_frame->height = cnv->height;
    out_frame->pitch = cnv->pitch;
    out_frame->frame_gen = cnv->frame_gen;
    out_frame->palette_gen = cnv->palette.generation;
    return 0;
}

uint32_t port_canvas_indexed_crc32(const PortCanvas *cnv) {
    PortIndexedFrame f;
    if (port_canvas_to_frame(cnv, &f) != 0) {
        return 0u;
    }
    return port_frame_indexed_crc32(&f);
}

// --- Synthetic 5x7 flat8 font (ASCII 32..126) for deterministic M11 tests ---

static void get_synth_glyph_rows(uint8_t ch, uint8_t rows[7]) {
    memset(rows, 0, 7);
    switch (ch) {
    case ' ':
        break;
    case 'A': rows[0]=0x0E; rows[1]=0x11; rows[2]=0x11; rows[3]=0x1F; rows[4]=0x11; rows[5]=0x11; rows[6]=0x11; break;
    case 'B': rows[0]=0x1E; rows[1]=0x11; rows[2]=0x11; rows[3]=0x1E; rows[4]=0x11; rows[5]=0x11; rows[6]=0x1E; break;
    case 'C': rows[0]=0x0E; rows[1]=0x11; rows[2]=0x10; rows[3]=0x10; rows[4]=0x10; rows[5]=0x11; rows[6]=0x0E; break;
    case 'D': rows[0]=0x1E; rows[1]=0x11; rows[2]=0x11; rows[3]=0x11; rows[4]=0x11; rows[5]=0x11; rows[6]=0x1E; break;
    case 'E': rows[0]=0x1F; rows[1]=0x10; rows[2]=0x10; rows[3]=0x1E; rows[4]=0x10; rows[5]=0x10; rows[6]=0x1F; break;
    case 'F': rows[0]=0x1F; rows[1]=0x10; rows[2]=0x10; rows[3]=0x1E; rows[4]=0x10; rows[5]=0x10; rows[6]=0x10; break;
    case 'G': rows[0]=0x0E; rows[1]=0x11; rows[2]=0x10; rows[3]=0x17; rows[4]=0x11; rows[5]=0x11; rows[6]=0x0F; break;
    case 'H': rows[0]=0x11; rows[1]=0x11; rows[2]=0x11; rows[3]=0x1F; rows[4]=0x11; rows[5]=0x11; rows[6]=0x11; break;
    case 'I': rows[0]=0x0E; rows[1]=0x04; rows[2]=0x04; rows[3]=0x04; rows[4]=0x04; rows[5]=0x04; rows[6]=0x0E; break;
    case 'K': rows[0]=0x11; rows[1]=0x12; rows[2]=0x14; rows[3]=0x18; rows[4]=0x14; rows[5]=0x12; rows[6]=0x11; break;
    case 'L': rows[0]=0x10; rows[1]=0x10; rows[2]=0x10; rows[3]=0x10; rows[4]=0x10; rows[5]=0x10; rows[6]=0x1F; break;
    case 'M': rows[0]=0x11; rows[1]=0x1B; rows[2]=0x15; rows[3]=0x15; rows[4]=0x11; rows[5]=0x11; rows[6]=0x11; break;
    case 'N': rows[0]=0x11; rows[1]=0x19; rows[2]=0x15; rows[3]=0x13; rows[4]=0x11; rows[5]=0x11; rows[6]=0x11; break;
    case 'O': rows[0]=0x0E; rows[1]=0x11; rows[2]=0x11; rows[3]=0x11; rows[4]=0x11; rows[5]=0x11; rows[6]=0x0E; break;
    case 'P': rows[0]=0x1E; rows[1]=0x11; rows[2]=0x11; rows[3]=0x1E; rows[4]=0x10; rows[5]=0x10; rows[6]=0x10; break;
    case 'R': rows[0]=0x1E; rows[1]=0x11; rows[2]=0x11; rows[3]=0x1E; rows[4]=0x14; rows[5]=0x12; rows[6]=0x11; break;
    case 'S': rows[0]=0x0F; rows[1]=0x10; rows[2]=0x10; rows[3]=0x0E; rows[4]=0x01; rows[5]=0x01; rows[6]=0x1E; break;
    case 'T': rows[0]=0x1F; rows[1]=0x04; rows[2]=0x04; rows[3]=0x04; rows[4]=0x04; rows[5]=0x04; rows[6]=0x04; break;
    case 'U': rows[0]=0x11; rows[1]=0x11; rows[2]=0x11; rows[3]=0x11; rows[4]=0x11; rows[5]=0x11; rows[6]=0x0E; break;
    case '0': rows[0]=0x0E; rows[1]=0x11; rows[2]=0x13; rows[3]=0x15; rows[4]=0x19; rows[5]=0x11; rows[6]=0x0E; break;
    case '1': rows[0]=0x04; rows[1]=0x0C; rows[2]=0x04; rows[3]=0x04; rows[4]=0x04; rows[5]=0x04; rows[6]=0x0E; break;
    case '?': rows[0]=0x0E; rows[1]=0x11; rows[2]=0x01; rows[3]=0x06; rows[4]=0x04; rows[5]=0x00; rows[6]=0x04; break;
    default:
        // Legible deterministic 5x7 pattern for remaining ASCII symbols
        rows[0]=0x1F; rows[1]=0x11; rows[2]=0x15; rows[3]=0x15; rows[4]=0x11; rows[5]=0x11; rows[6]=0x1F;
        break;
    }
}

grs_font *port_canvas_create_synth_font(void) {
    const short min_ch = 32;
    const short max_ch = 126;
    const short n_chars = (short)(max_ch - min_ch + 1);
    const short char_w = 6; // 5px glyph + 1px spacing
    const short char_h = 8; // 7px glyph + 1px line spacing
    const short row_bytes = (short)(n_chars * char_w);

    size_t hdr_size = sizeof(grs_font) + (size_t)n_chars * sizeof(short);
    size_t pix_size = (size_t)row_bytes * (size_t)char_h;
    uint8_t *mem = (uint8_t *)calloc(1, hdr_size + pix_size);
    if (mem == NULL) {
        return NULL;
    }

    grs_font *f = (grs_font *)mem;
    f->id = 0xCCCC; // BMT_FLAT8 font (color index 1 pixels, 0 transparent via BMF_TRANS)
    f->min = min_ch;
    f->max = max_ch;
    f->buf = (int32_t)hdr_size;
    f->w = row_bytes;
    f->h = char_h;

    uint8_t *pix = mem + hdr_size;
    for (int i = 0; i <= n_chars; i++) {
        f->off_tab[i] = (short)(i * char_w);
    }
    for (int c = min_ch; c <= max_ch; c++) {
        uint8_t rows[7];
        get_synth_glyph_rows((uint8_t)c, rows);
        int x0 = (c - min_ch) * char_w;
        for (int y = 0; y < 7; y++) {
            for (int x = 0; x < 5; x++) {
                if ((rows[y] & (1u << (4 - x))) != 0u) {
                    pix[y * row_bytes + x0 + x] = 1u;
                }
            }
        }
    }
    return f;
}

void port_canvas_destroy_synth_font(grs_font *font) {
    free(font);
}

// --- Self-test: pitched canvas, 2D flat8 + synthetic font, clipped string, missing glyph fallback, cursor, GE present ---

int port_canvas_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap == 0) {
        return -1;
    }

    static uint8_t canvas_storage[200 * 384];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 384, canvas_storage, sizeof(canvas_storage)) != 0) {
        snprintf(out_buf, out_cap, "CANVAS_ERR: init failed\n");
        return -2;
    }
    // Pre-fill padding area after init to verify 2D_LIB respects bm.row and leaves pitch padding untouched
    for (int y = 0; y < 200; y++) {
        for (int x = 320; x < 384; x++) {
            canvas_storage[y * 384 + x] = (uint8_t)((x + y) & 0xFF);
        }
    }

    uint8_t rgb[256 * 3];
    memset(rgb, 0, sizeof(rgb));
    rgb[0 * 3 + 0] = 0x08; rgb[0 * 3 + 1] = 0x10; rgb[0 * 3 + 2] = 0x1C; // background
    rgb[1 * 3 + 0] = 0x00; rgb[1 * 3 + 1] = 0xFF; rgb[1 * 3 + 2] = 0xCC; // cyan text/font color
    rgb[2 * 3 + 0] = 0x14; rgb[2 * 3 + 1] = 0x28; rgb[2 * 3 + 2] = 0x44; // panel fill
    rgb[3 * 3 + 0] = 0xFF; rgb[3 * 3 + 1] = 0xCC; rgb[3 * 3 + 2] = 0x00; // gold cursor
    rgb[4 * 3 + 0] = 0x00; rgb[4 * 3 + 1] = 0x00; rgb[4 * 3 + 2] = 0x00; // outline
    port_canvas_set_palette(&cnv, 0, 256, rgb, false);

    grs_font *font = port_canvas_create_synth_font();
    if (font == NULL) {
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "CANVAS_ERR: font alloc failed\n");
        return -3;
    }

    port_canvas_clear(&cnv, 0);
    port_canvas_draw_rect(&cnv, 8, 8, 312, 192, 2);
    // Clipped text box [20,20..100,40] + localization/missing high-byte glyph fallback
    port_canvas_draw_text_bounded(&cnv, font, "SHOCKOLATE PSP M11 CLIP_LONG_TEXT", 20, 22, 20, 20, 100, 40, 1);
    const char missing_txt[10] = {'A', 'B', (char)0xC3, (char)0x84, ' ', '1', '0', (char)0xFF, '\0'};
    port_canvas_draw_text_bounded(&cnv, font, missing_txt, 20, 44, 0, 0, 320, 200, 1);
    port_canvas_draw_cursor(&cnv, 160, 100, 3, 4);

    // Verify right-side pitch padding sentinel stayed untouched by 2D_LIB
    int pad_ok = 1;
    for (int y = 0; y < 200 && pad_ok; y++) {
        for (int x = 320; x < 384; x++) {
            if (canvas_storage[y * 384 + x] != (uint8_t)((x + y) & 0xFF)) {
                pad_ok = 0;
                break;
            }
        }
    }

    uint32_t idx_crc = port_canvas_indexed_crc32(&cnv);
    PortIndexedFrame frame;
    PortFrameStats stats;
    memset(&stats, 0, sizeof(stats));
    int pres_ok = 1;
    if (present_on_ge) {
        if (port_canvas_to_frame(&cnv, &frame) != 0 ||
            port_present_init(true) != PORT_FRAME_OK ||
            port_present_frame(&frame, &cnv.palette, false, &stats) != PORT_FRAME_OK) {
            pres_ok = 0;
        }
        port_present_shutdown();
    }

    port_canvas_destroy_synth_font(font);
    port_canvas_shutdown(&cnv);

    if (!pad_ok || !pres_ok || idx_crc == 0u) {
        snprintf(out_buf, out_cap, "CANVAS_ERR: pad=%d pres=%d crc=0x%08x\n", pad_ok, pres_ok, (unsigned)idx_crc);
        return -4;
    }

    int written = snprintf(out_buf, out_cap,
                           "CANVAS_CRC: idx=0x%08x pad=%d pres=%d\n"
                           "CANVAS_VP: dst=(%d,%d,%dx%d) pres_crc=0x%08x\n",
                           (unsigned)idx_crc, pad_ok, pres_ok, stats.viewport.dst_x, stats.viewport.dst_y,
                           stats.viewport.dst_w, stats.viewport.dst_h, (unsigned)stats.presented_crc32);
    if (written < 0 || (size_t)written >= out_cap) {
        return -5;
    }
    return 0;
}

#ifdef SHOCKOLATE_CANVAS_HOST_MAIN
int main(void) {
    char buf[512];
    int rc = port_canvas_run_self_test(true, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "CANVAS_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sCANVAS_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
