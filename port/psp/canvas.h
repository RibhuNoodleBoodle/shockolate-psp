#ifndef SHOCKOLATE_PORT_PSP_CANVAS_H
#define SHOCKOLATE_PORT_PSP_CANVAS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "2d.h"
#include "port/frame.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_CANVAS_TEXT_MAX 256u

typedef struct PortCanvas {
    bool initialized;
    int width;
    int height;
    int pitch;
    uint8_t *pixels;
    grs_canvas canvas;
    PortPalette256 palette;
    uint32_t frame_gen;
} PortCanvas;

int port_canvas_init(PortCanvas *cnv, int width, int height, int pitch, uint8_t *backing_buf,
                     size_t backing_bytes);
void port_canvas_shutdown(PortCanvas *cnv);

void port_canvas_set_palette(PortCanvas *cnv, int index, int count, const uint8_t *rgb,
                             bool use_cutscene_palette);
void port_canvas_clear(PortCanvas *cnv, uint8_t color_idx);
void port_canvas_draw_rect(PortCanvas *cnv, short left, short top, short right, short bot, uint8_t color_idx);
void port_canvas_draw_text_bounded(PortCanvas *cnv, grs_font *font, const char *text, short x, short y,
                                   short clip_l, short clip_t, short clip_r, short clip_b,
                                   uint8_t fg_color);
void port_canvas_draw_cursor(PortCanvas *cnv, short x, short y, uint8_t fg_color, uint8_t outline_color);

int port_canvas_to_frame(const PortCanvas *cnv, PortIndexedFrame *out_frame);
uint32_t port_canvas_indexed_crc32(const PortCanvas *cnv);

grs_font *port_canvas_create_synth_font(void);
void port_canvas_destroy_synth_font(grs_font *font);

int port_canvas_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_PSP_CANVAS_H
