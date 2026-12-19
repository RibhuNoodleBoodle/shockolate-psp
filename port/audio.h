#ifndef SHOCKOLATE_PORT_AUDIO_H
#define SHOCKOLATE_PORT_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// M04 measured PSP audio device configuration (single shared sink)
#define PORT_AUDIO_FREQ 48000u
#define PORT_AUDIO_CHANNELS 2u
#define PORT_AUDIO_FRAME_SAMPLES 1024u
#define PORT_AUDIO_VOICES 16u
#define PORT_AUDIO_RING_FRAMES 4096u
#define PORT_AUDIO_VOICE_COPY_CAP 4096u

#define PORT_AUDIO_OK 0
#define PORT_AUDIO_ERR_INVALID -1
#define PORT_AUDIO_ERR_STATE -2
#define PORT_AUDIO_ERR_FULL -3
#define PORT_AUDIO_ERR_BAD_HANDLE -4
#define PORT_AUDIO_ERR_UNDERFLOW -5

typedef enum PortAudioSampleOwner {
    PORT_AUDIO_OWN_NONE = 0,
    PORT_AUDIO_OWN_BORROWED = 1, // caller owns read-only PCM buffer for voice lifetime
    PORT_AUDIO_OWN_COPIED = 2    // copied into voice's preallocated bounded storage
} PortAudioSampleOwner;

typedef struct PortAudioVoice {
    bool active;
    uint32_t generation;
    int snd_ref;
    uint8_t vol; // 0..255 (Shockolate snd_digi_parms.vol)
    uint8_t pan; // 1 (left) .. 64 (center) .. 127 (right)
    int loops;   // <=0 infinite loop, >=1 finite loop count remaining
    PortAudioSampleOwner ownership;
    const int16_t *pcm;
    size_t frame_count;
    size_t cursor;
    int16_t copy_buf[PORT_AUDIO_VOICE_COPY_CAP];
} PortAudioVoice;

typedef struct PortAudioCounters {
    uint32_t opens;
    uint32_t closes;
    uint32_t reopens;
    uint32_t voices_started;
    uint32_t voices_stopped;
    uint32_t invalid_handle_calls;
    uint32_t underflow_events;
    uint32_t underflow_silence_frames;
    uint32_t suspend_drains;
    uint64_t frames_mixed;
    uint64_t frames_pulled;
} PortAudioCounters;

typedef struct PortAudioSystem {
    bool initialized;
    bool device_open;
    bool suspended;
    bool use_psp_hw;
    int hw_channel_reserved;
    uint32_t freq;
    uint8_t channels;
    uint32_t period_samples;
    uint32_t next_gen;

    PortAudioVoice voices[PORT_AUDIO_VOICES];

    // Preallocated stereo interleaved int16 mix ring (PORT_AUDIO_RING_FRAMES * 2 samples)
    int16_t mix_ring[PORT_AUDIO_RING_FRAMES * PORT_AUDIO_CHANNELS];
    size_t ring_read;
    size_t ring_write;
    size_t ring_count;

    // Auxiliary mono/stereo PCM stream ring slot for M23 speech / M24 music feed
    int16_t aux_ring[PORT_AUDIO_RING_FRAMES * PORT_AUDIO_CHANNELS];
    size_t aux_read;
    size_t aux_write;
    size_t aux_count;

    PortAudioCounters counts;
} PortAudioSystem;

int port_audio_init(PortAudioSystem *sys, bool use_psp_hw);
void port_audio_shutdown(PortAudioSystem *sys);

int port_audio_open_device(PortAudioSystem *sys);
void port_audio_close_device(PortAudioSystem *sys);

void port_audio_suspend(PortAudioSystem *sys);
void port_audio_resume(PortAudioSystem *sys);

// Start SFX voice (returns generation-tagged handle >= 1 in *out_handle).
int port_audio_play_mono_s16(PortAudioSystem *sys, int snd_ref, const int16_t *pcm,
                             size_t frame_count, uint8_t vol, uint8_t pan, int loops,
                             bool take_copy, int32_t *out_handle);
int port_audio_stop_voice(PortAudioSystem *sys, int32_t handle);
void port_audio_stop_all(PortAudioSystem *sys);
int port_audio_update_voice(PortAudioSystem *sys, int32_t handle, uint8_t vol, uint8_t pan);
bool port_audio_is_playing(const PortAudioSystem *sys, int32_t handle);

// Auxiliary stereo S16 stream enqueue (shared single sink for M23 cutscenes/speech & M24 music).
int port_audio_push_aux_stereo(PortAudioSystem *sys, const int16_t *stereo_s16, size_t frames);

// Mix active voices + aux into mix_ring; returns frames written.
size_t port_audio_mix_frames(PortAudioSystem *sys, size_t frames);

// Pull mixed frames for hardware callback; pads silence on underflow or suspend.
int port_audio_callback_pull(PortAudioSystem *sys, int16_t *out_stereo_s16, size_t frames);

int port_audio_run_self_test(bool use_psp_hw, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_AUDIO_H
