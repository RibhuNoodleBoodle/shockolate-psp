#ifndef SHOCKOLATE_PORT_STREAM_H
#define SHOCKOLATE_PORT_STREAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "port/audio.h"
#include "port/psp/canvas.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_STREAM_MAX_CHUNKS 8u
#define PORT_STREAM_CHUNK_MAX_BYTES 8192u // MOVIE_DEFAULT_BLOCKLEN
#define PORT_STREAM_MAX_FRAMES 32u

#define PORT_STREAM_OK 0
#define PORT_STREAM_ERR_INVALID -1
#define PORT_STREAM_ERR_STATE -2
#define PORT_STREAM_ERR_FULL -3
#define PORT_STREAM_ERR_TRUNCATED -4

typedef enum PortStreamKind {
    PORT_STREAM_NONE = 0,
    PORT_STREAM_CUTSCENE = 1,
    PORT_STREAM_AUDIOLOG = 2
} PortStreamKind;

typedef struct PortStreamFrameDesc {
    uint64_t pts_ms;
    uint8_t fill_color;
    uint8_t pal_index;
    uint8_t pal_count;
    uint8_t pal_rgb[256 * 3];
} PortStreamFrameDesc;

typedef struct PortStreamChunk {
    bool in_use;
    size_t declared_len;
    size_t actual_len;
    size_t cursor;
    uint8_t data[PORT_STREAM_CHUNK_MAX_BYTES];
} PortStreamChunk;

typedef struct PortStreamPlayer {
    bool initialized;
    bool active;
    bool paused;
    bool eof_reached;
    bool skipped;
    PortStreamKind kind;

    PortAudioSystem *audio;
    PortCanvas *canvas;

    uint32_t src_rate;
    uint8_t volume; // 0..100
    uint32_t resamp_phase_q16;
    int16_t prev_sample;
    uint64_t samples_rendered_48k;
    uint64_t sample_clock_ms;

    // Palette backup / cutscene state (restored on skip, EOF, or truncation)
    PortPalette256 saved_palette;
    bool has_saved_palette;
    uint32_t palette_restores;
    uint32_t palette_updates;

    // Bounded frame table + chunk queue
    PortStreamFrameDesc frames[PORT_STREAM_MAX_FRAMES];
    size_t frame_count;
    size_t next_frame_idx;
    size_t frames_presented;
    uint32_t frame_period_ms;
    uint32_t max_drift_frames;

    PortStreamChunk chunks[PORT_STREAM_MAX_CHUNKS];
    size_t chunk_head;
    size_t chunk_tail;
    size_t chunk_count;
    uint32_t active_buffers;
    uint32_t total_chunks_pushed;
    uint32_t trace_crc;
} PortStreamPlayer;

int port_stream_init(PortStreamPlayer *st, PortAudioSystem *audio, PortCanvas *canvas);
void port_stream_shutdown(PortStreamPlayer *st);

int port_stream_start_cutscene(PortStreamPlayer *st, uint32_t src_rate, uint32_t frame_period_ms,
                               const uint8_t init_pal_rgb[256 * 3]);
int port_stream_start_audiolog(PortStreamPlayer *st, uint32_t src_rate, uint8_t volume);

int port_stream_add_frame(PortStreamPlayer *st, uint64_t pts_ms, uint8_t fill_color,
                          uint8_t pal_index, uint8_t pal_count, const uint8_t *pal_rgb);
int port_stream_push_audio_chunk(PortStreamPlayer *st, const uint8_t *u8_pcm, size_t declared_len,
                                 size_t actual_len);

void port_stream_set_paused(PortStreamPlayer *st, bool paused);
void port_stream_skip(PortStreamPlayer *st);
int port_stream_step(PortStreamPlayer *st, size_t audio_frames_to_pull, bool present_on_ge,
                     uint32_t *out_pres_crc);

int port_stream_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_STREAM_H
