#ifndef SHOCKOLATE_PORT_FRAME_H
#define SHOCKOLATE_PORT_FRAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "port/pointer.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_FRAME_PALETTE_COLORS 256u
#define PORT_FRAME_MAX_W 1024
#define PORT_FRAME_MAX_H 512
#define PORT_FRAME_MAX_PITCH 2048
#define PORT_FRAME_STRIP_MAX_W 512

typedef enum PortFrameStatus {
    PORT_FRAME_OK = 0,
    PORT_FRAME_ERR_INVALID = -1,
    PORT_FRAME_ERR_INVALID_PITCH = -2,
    PORT_FRAME_ERR_UNSUPPORTED_DIM = -3,
    PORT_FRAME_ERR_T8_UNAVAILABLE = -4,
    PORT_FRAME_ERR_GE = -5
} PortFrameStatus;

typedef enum PortPresentMode {
    PORT_PRESENT_MODE_T8_CLUT = 0,
    PORT_PRESENT_MODE_CPU16_FALLBACK = 1
} PortPresentMode;

typedef struct PortIndexedFrame {
    const uint8_t *pixels;
    int width;
    int height;
    int pitch;
    uint32_t frame_gen;
    uint32_t palette_gen;
} PortIndexedFrame;

typedef struct PortPalette256 {
    uint32_t abgr[PORT_FRAME_PALETTE_COLORS];
    uint32_t generation;
    bool use_cutscene_palette;
} PortPalette256;

typedef struct PortFrameStats {
    uint32_t indexed_crc32;
    uint32_t palette_crc32;
    uint32_t presented_crc32;
    uint32_t strips_drawn;
    PortPresentMode active_mode;
    PortViewport viewport;
} PortFrameStats;

void port_palette_set_rgb(PortPalette256 *pal, int index, int count, const uint8_t *rgb,
                          bool use_cutscene_palette);
uint32_t port_frame_crc32(const void *data, size_t len);
uint32_t port_frame_indexed_crc32(const PortIndexedFrame *frame);

int port_present_init(bool allow_t8);
void port_present_shutdown(void);
int port_present_frame(const PortIndexedFrame *frame, const PortPalette256 *pal, bool force_cpu16,
                       PortFrameStats *out_stats);

int port_present_run_self_test(char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_FRAME_H
