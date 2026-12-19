#include "port/audio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __PSP__
#include <pspaudio.h>
#endif

static uint32_t audio_crc32_i16(uint32_t crc, int16_t sample) {
    uint32_t v = (uint16_t)sample;
    crc ^= v;
    for (int i = 0; i < 8; i++) {
        uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
        crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
    return crc;
}

static int32_t audio_clamp_s16(int32_t v) {
    if (v > 32767) {
        return 32767;
    }
    if (v < -32768) {
        return -32768;
    }
    return v;
}

static int32_t audio_encode_handle(uint32_t slot, uint32_t gen) {
    return (int32_t)((gen << 8) | (slot & 0xFFu));
}

static int audio_resolve_handle(const PortAudioSystem *sys, int32_t handle, uint32_t *out_slot) {
    if (sys == NULL || !sys->initialized || handle <= 0) {
        return PORT_AUDIO_ERR_BAD_HANDLE;
    }
    uint32_t slot = (uint32_t)handle & 0xFFu;
    uint32_t gen = ((uint32_t)handle >> 8);
    if (slot >= PORT_AUDIO_VOICES || gen == 0u) {
        return PORT_AUDIO_ERR_BAD_HANDLE;
    }
    const PortAudioVoice *v = &sys->voices[slot];
    if (!v->active || v->generation != gen) {
        return PORT_AUDIO_ERR_BAD_HANDLE;
    }
    *out_slot = slot;
    return PORT_AUDIO_OK;
}

static void audio_clear_voice(PortAudioVoice *v) {
    uint32_t prev_gen = v->generation;
    memset(v, 0, sizeof(*v));
    v->generation = prev_gen;
}

// Compute Q8 (0..256) L/R channel gains from Shockolate vol (0..255) & pan (1..127)
static void audio_compute_gains(uint8_t vol, uint8_t pan, int32_t *out_lgain, int32_t *out_rgain) {
    uint32_t p = pan;
    if (p < 1u) {
        p = 1u;
    } else if (p > 127u) {
        p = 127u;
    }
    // pan=1 -> L=254, R=2; pan=64 -> L=128, R=128; pan=127 -> L=2, R=254
    uint32_t r_pan = p * 2u;
    uint32_t l_pan = 256u - r_pan;
    *out_lgain = (int32_t)((((uint32_t)vol * 256u) / 255u) * l_pan) >> 8;
    *out_rgain = (int32_t)((((uint32_t)vol * 256u) / 255u) * r_pan) >> 8;
}

int port_audio_init(PortAudioSystem *sys, bool use_psp_hw) {
    if (sys == NULL) {
        return PORT_AUDIO_ERR_INVALID;
    }
    memset(sys, 0, sizeof(*sys));
    sys->freq = PORT_AUDIO_FREQ;
    sys->channels = PORT_AUDIO_CHANNELS;
    sys->period_samples = PORT_AUDIO_FRAME_SAMPLES;
    sys->use_psp_hw = use_psp_hw;
    sys->next_gen = 1u;
    sys->initialized = true;
    return PORT_AUDIO_OK;
}

int port_audio_open_device(PortAudioSystem *sys) {
    if (sys == NULL || !sys->initialized) {
        return PORT_AUDIO_ERR_INVALID;
    }
    if (sys->device_open) {
        return PORT_AUDIO_OK; // Single shared audio sink
    }

#ifdef __PSP__
    if (sys->use_psp_hw) {
        int rc = sceAudioSRCChReserve((int)sys->period_samples, (int)sys->freq, (int)sys->channels);
        if (rc < 0) {
            return PORT_AUDIO_ERR_STATE;
        }
        sys->hw_channel_reserved = 1;
    }
#endif

    sys->ring_read = 0;
    sys->ring_write = 0;
    sys->ring_count = 0;
    sys->aux_read = 0;
    sys->aux_write = 0;
    sys->aux_count = 0;
    sys->suspended = false;
    sys->device_open = true;
    sys->counts.opens++;
    if (sys->counts.opens > 1u) {
        sys->counts.reopens++;
    }
    return PORT_AUDIO_OK;
}

void port_audio_close_device(PortAudioSystem *sys) {
    if (sys == NULL || !sys->initialized || !sys->device_open) {
        return;
    }
#ifdef __PSP__
    if (sys->use_psp_hw && sys->hw_channel_reserved != 0) {
        (void)sceAudioSRCChRelease();
        sys->hw_channel_reserved = 0;
    }
#endif
    sys->ring_read = 0;
    sys->ring_write = 0;
    sys->ring_count = 0;
    sys->device_open = false;
    sys->counts.closes++;
}

void port_audio_shutdown(PortAudioSystem *sys) {
    if (sys == NULL || !sys->initialized) {
        return;
    }
    port_audio_stop_all(sys);
    port_audio_close_device(sys);
    memset(sys, 0, sizeof(*sys));
}

void port_audio_suspend(PortAudioSystem *sys) {
    if (sys == NULL || !sys->initialized) {
        return;
    }
    sys->suspended = true;
    // Drain mix & aux rings cleanly on suspend so stale audio cannot replay on resume
    sys->ring_read = 0;
    sys->ring_write = 0;
    sys->ring_count = 0;
    sys->aux_read = 0;
    sys->aux_write = 0;
    sys->aux_count = 0;
    memset(sys->mix_ring, 0, sizeof(sys->mix_ring));
    sys->counts.suspend_drains++;
}

void port_audio_resume(PortAudioSystem *sys) {
    if (sys == NULL || !sys->initialized) {
        return;
    }
    sys->suspended = false;
}

int port_audio_play_mono_s16(PortAudioSystem *sys, int snd_ref, const int16_t *pcm,
                             size_t frame_count, uint8_t vol, uint8_t pan, int loops,
                             bool take_copy, int32_t *out_handle) {
    if (sys == NULL || !sys->initialized || !sys->device_open || pcm == NULL || frame_count == 0u ||
        out_handle == NULL) {
        return PORT_AUDIO_ERR_INVALID;
    }
    if (take_copy && frame_count > PORT_AUDIO_VOICE_COPY_CAP) {
        return PORT_AUDIO_ERR_INVALID;
    }

    int free_slot = -1;
    for (int i = 0; i < (int)PORT_AUDIO_VOICES; i++) {
        if (!sys->voices[i].active) {
            free_slot = i;
            break;
        }
    }
    if (free_slot < 0) {
        return PORT_AUDIO_ERR_FULL;
    }

    PortAudioVoice *v = &sys->voices[free_slot];
    audio_clear_voice(v);
    v->generation = sys->next_gen++;
    if (sys->next_gen == 0u) {
        sys->next_gen = 1u;
    }
    v->active = true;
    v->snd_ref = snd_ref;
    v->vol = vol;
    v->pan = (pan < 1u) ? 1u : ((pan > 127u) ? 127u : pan);
    v->loops = loops;
    v->frame_count = frame_count;
    v->cursor = 0u;
    if (take_copy) {
        memcpy(v->copy_buf, pcm, frame_count * sizeof(int16_t));
        v->pcm = v->copy_buf;
        v->ownership = PORT_AUDIO_OWN_COPIED;
    } else {
        v->pcm = pcm;
        v->ownership = PORT_AUDIO_OWN_BORROWED;
    }

    sys->counts.voices_started++;
    *out_handle = audio_encode_handle((uint32_t)free_slot, v->generation);
    return PORT_AUDIO_OK;
}

int port_audio_stop_voice(PortAudioSystem *sys, int32_t handle) {
    if (sys == NULL || !sys->initialized) {
        return PORT_AUDIO_ERR_INVALID;
    }
    uint32_t slot = 0;
    if (audio_resolve_handle(sys, handle, &slot) != PORT_AUDIO_OK) {
        sys->counts.invalid_handle_calls++;
        return PORT_AUDIO_ERR_BAD_HANDLE;
    }
    audio_clear_voice(&sys->voices[slot]);
    sys->counts.voices_stopped++;
    return PORT_AUDIO_OK;
}

void port_audio_stop_all(PortAudioSystem *sys) {
    if (sys == NULL || !sys->initialized) {
        return;
    }
    for (uint32_t i = 0; i < PORT_AUDIO_VOICES; i++) {
        if (sys->voices[i].active) {
            audio_clear_voice(&sys->voices[i]);
            sys->counts.voices_stopped++;
        }
    }
}

int port_audio_update_voice(PortAudioSystem *sys, int32_t handle, uint8_t vol, uint8_t pan) {
    if (sys == NULL || !sys->initialized) {
        return PORT_AUDIO_ERR_INVALID;
    }
    uint32_t slot = 0;
    if (audio_resolve_handle(sys, handle, &slot) != PORT_AUDIO_OK) {
        sys->counts.invalid_handle_calls++;
        return PORT_AUDIO_ERR_BAD_HANDLE;
    }
    sys->voices[slot].vol = vol;
    sys->voices[slot].pan = (pan < 1u) ? 1u : ((pan > 127u) ? 127u : pan);
    return PORT_AUDIO_OK;
}

bool port_audio_is_playing(const PortAudioSystem *sys, int32_t handle) {
    uint32_t slot = 0;
    return (audio_resolve_handle(sys, handle, &slot) == PORT_AUDIO_OK);
}

int port_audio_push_aux_stereo(PortAudioSystem *sys, const int16_t *stereo_s16, size_t frames) {
    if (sys == NULL || !sys->initialized || !sys->device_open || stereo_s16 == NULL) {
        return PORT_AUDIO_ERR_INVALID;
    }
    if (sys->suspended) {
        return 0;
    }
    size_t space = PORT_AUDIO_RING_FRAMES - sys->aux_count;
    size_t n = (frames < space) ? frames : space;
    for (size_t i = 0; i < n; i++) {
        size_t idx = sys->aux_write * PORT_AUDIO_CHANNELS;
        sys->aux_ring[idx] = stereo_s16[i * 2u];
        sys->aux_ring[idx + 1u] = stereo_s16[i * 2u + 1u];
        sys->aux_write = (sys->aux_write + 1u) % PORT_AUDIO_RING_FRAMES;
        sys->aux_count++;
    }
    return (int)n;
}

size_t port_audio_mix_frames(PortAudioSystem *sys, size_t frames) {
    if (sys == NULL || !sys->initialized || !sys->device_open || sys->suspended) {
        return 0u;
    }
    size_t space = PORT_AUDIO_RING_FRAMES - sys->ring_count;
    size_t to_mix = (frames < space) ? frames : space;

    for (size_t f = 0; f < to_mix; f++) {
        int32_t acc_l = 0;
        int32_t acc_r = 0;

        for (uint32_t i = 0; i < PORT_AUDIO_VOICES; i++) {
            PortAudioVoice *v = &sys->voices[i];
            if (!v->active || v->pcm == NULL) {
                continue;
            }
            int32_t sample = (int32_t)v->pcm[v->cursor];
            int32_t lg = 0;
            int32_t rg = 0;
            audio_compute_gains(v->vol, v->pan, &lg, &rg);
            acc_l += (sample * lg) >> 8;
            acc_r += (sample * rg) >> 8;

            v->cursor++;
            if (v->cursor >= v->frame_count) {
                if (v->loops <= 0) {
                    v->cursor = 0u; // infinite loop
                } else if (v->loops > 1) {
                    v->loops--;
                    v->cursor = 0u;
                } else {
                    audio_clear_voice(v);
                }
            }
        }

        if (sys->aux_count > 0u) {
            size_t aidx = sys->aux_read * PORT_AUDIO_CHANNELS;
            acc_l += (int32_t)sys->aux_ring[aidx];
            acc_r += (int32_t)sys->aux_ring[aidx + 1u];
            sys->aux_read = (sys->aux_read + 1u) % PORT_AUDIO_RING_FRAMES;
            sys->aux_count--;
        }

        size_t oidx = sys->ring_write * PORT_AUDIO_CHANNELS;
        sys->mix_ring[oidx] = (int16_t)audio_clamp_s16(acc_l);
        sys->mix_ring[oidx + 1u] = (int16_t)audio_clamp_s16(acc_r);
        sys->ring_write = (sys->ring_write + 1u) % PORT_AUDIO_RING_FRAMES;
        sys->ring_count++;
    }

    sys->counts.frames_mixed += to_mix;
    return to_mix;
}

int port_audio_callback_pull(PortAudioSystem *sys, int16_t *out_stereo_s16, size_t frames) {
    if (sys == NULL || out_stereo_s16 == NULL || frames == 0u) {
        return PORT_AUDIO_ERR_INVALID;
    }
    if (!sys->initialized || !sys->device_open || sys->suspended) {
        memset(out_stereo_s16, 0, frames * PORT_AUDIO_CHANNELS * sizeof(int16_t));
        sys->counts.underflow_events++;
        sys->counts.underflow_silence_frames += (uint32_t)frames;
        return PORT_AUDIO_ERR_UNDERFLOW;
    }

    size_t avail = (frames < sys->ring_count) ? frames : sys->ring_count;
    for (size_t i = 0; i < avail; i++) {
        size_t idx = sys->ring_read * PORT_AUDIO_CHANNELS;
        out_stereo_s16[i * 2u] = sys->mix_ring[idx];
        out_stereo_s16[i * 2u + 1u] = sys->mix_ring[idx + 1u];
        sys->ring_read = (sys->ring_read + 1u) % PORT_AUDIO_RING_FRAMES;
        sys->ring_count--;
    }

    sys->counts.frames_pulled += avail;
    if (avail < frames) {
        size_t rem = frames - avail;
        memset(out_stereo_s16 + (avail * PORT_AUDIO_CHANNELS), 0,
               rem * PORT_AUDIO_CHANNELS * sizeof(int16_t));
        sys->counts.underflow_events++;
        sys->counts.underflow_silence_frames += (uint32_t)rem;
        return PORT_AUDIO_ERR_UNDERFLOW;
    }
    return PORT_AUDIO_OK;
}

int port_audio_run_self_test(bool use_psp_hw, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }
    int32_t tmp_h = 0;
    int16_t tmp_s[4] = {1000, 1000, 1000, 1000};
    if (port_audio_init(NULL, false) != PORT_AUDIO_ERR_INVALID ||
        port_audio_play_mono_s16(NULL, 1, tmp_s, 4, 255, 64, 1, true, &tmp_h) !=
            PORT_AUDIO_ERR_INVALID) {
        snprintf(out_buf, out_cap, "AUDIO_ERR: null guard failed\n");
        return -2;
    }

    static PortAudioSystem sys;
    if (port_audio_init(&sys, use_psp_hw) != PORT_AUDIO_OK) {
        snprintf(out_buf, out_cap, "AUDIO_ERR: init failed\n");
        return -3;
    }

    // 1. Open single sink, close cleanly, and verify reopen succeeds cleanly
    if (port_audio_open_device(&sys) != PORT_AUDIO_OK) {
        port_audio_shutdown(&sys);
        snprintf(out_buf, out_cap, "AUDIO_ERR: first open failed\n");
        return -4;
    }
    port_audio_close_device(&sys);
    if (port_audio_open_device(&sys) != PORT_AUDIO_OK || sys.counts.reopens != 1u) {
        port_audio_shutdown(&sys);
        snprintf(out_buf, out_cap, "AUDIO_ERR: reopen failed\n");
        return -5;
    }

    // 2. Build deterministic 10 ms (480 samples @ 48 kHz) stereo-panned impulse + looping hum
    static int16_t imp_l[480];
    static int16_t imp_r[480];
    static int16_t hum_loop[240];
    for (int i = 0; i < 480; i++) {
        imp_l[i] = (i == 0 || i == 240) ? 16000 : ((i % 2 == 0) ? 4000 : -4000);
        imp_r[i] = (i == 0 || i == 240) ? 12000 : ((i % 3 == 0) ? 3000 : -3000);
    }
    for (int i = 0; i < 240; i++) {
        hum_loop[i] = (i < 120) ? 2000 : -2000;
    }

    // Test invalid/negative/stale handle safety first
    int inv1 = port_audio_stop_voice(&sys, 0);
    int inv2 = port_audio_stop_voice(&sys, -99);
    int inv3 = port_audio_update_voice(&sys, 0x0500FF, 100, 64);
    bool inv_safe = (inv1 == PORT_AUDIO_ERR_BAD_HANDLE && inv2 == PORT_AUDIO_ERR_BAD_HANDLE &&
                     inv3 == PORT_AUDIO_ERR_BAD_HANDLE && !port_audio_is_playing(&sys, -1));

    // Start borrowed looping hum -> update pan/vol -> stop via handle -> verify stale stop harmless
    int32_t h_loop = 0;
    port_audio_play_mono_s16(&sys, 0x101, hum_loop, 240, 128, 64, 0, false, &h_loop);
    bool loop_active = port_audio_is_playing(&sys, h_loop);
    port_audio_update_voice(&sys, h_loop, 200, 96);
    port_audio_stop_voice(&sys, h_loop);
    int stale_rc = port_audio_stop_voice(&sys, h_loop);
    bool loop_stopped = (loop_active && !port_audio_is_playing(&sys, h_loop) &&
                         stale_rc == PORT_AUDIO_ERR_BAD_HANDLE);

    // 3. Impulse stereo & concurrent timing test (total 960 frames = 20 ms):
    //    t=0ms..5ms (240f): Left impulse only (pan=1, copied ownership)
    //    t=5ms..10ms (240f): Left + Right concurrent (pan=1 + pan=127, borrowed ownership)
    //    t=10ms..15ms (240f): Right impulse continues while Left finishes cleanly
    //    t=15ms..20ms (240f): Both impulses finished -> exact zero silence
    int32_t h_left = 0;
    int32_t h_right = 0;
    port_audio_play_mono_s16(&sys, 0x201, imp_l, 480, 255, 1, 1, true, &h_left);
    port_audio_mix_frames(&sys, 240u); // [0..5ms)

    port_audio_play_mono_s16(&sys, 0x202, imp_r, 480, 255, 127, 1, false, &h_right);
    port_audio_mix_frames(&sys, 240u); // [5..10ms)
    bool left_done_at_10ms = !port_audio_is_playing(&sys, h_left);
    bool right_alive_at_10ms = port_audio_is_playing(&sys, h_right);

    port_audio_mix_frames(&sys, 480u); // [10..20ms)
    bool both_done_at_20ms =
        (!port_audio_is_playing(&sys, h_left) && !port_audio_is_playing(&sys, h_right));

    static int16_t pulled[1024 * 2];
    // Pull exact 960 frames + 64 extra frames -> triggers tail underflow padded with zero silence!
    int pull_rc = port_audio_callback_pull(&sys, pulled, 1024u);

    uint32_t l_only_energy = 0;
    uint32_t r_leak_0 = 0;
    uint32_t conc_l_energy = 0;
    uint32_t conc_r_energy = 0;
    uint32_t r_only_energy = 0;
    uint32_t tail_nonzero = 0;
    uint32_t audio_crc = 0x5A0D1001u;

    for (int f = 0; f < 1024; f++) {
        int16_t sl = pulled[f * 2];
        int16_t sr = pulled[f * 2 + 1];
        uint32_t al = (uint32_t)(sl < 0 ? -sl : sl);
        uint32_t ar = (uint32_t)(sr < 0 ? -sr : sr);
        audio_crc = audio_crc32_i16(audio_crc, sl);
        audio_crc = audio_crc32_i16(audio_crc, sr);
        if (f < 240) {
            l_only_energy += al;
            r_leak_0 += ar;
        } else if (f < 480) {
            conc_l_energy += al;
            conc_r_energy += ar;
        } else if (f < 720) {
            r_only_energy += ar;
        } else {
            if (sl != 0 || sr != 0) {
                tail_nonzero++;
            }
        }
    }

    // 4. Test callback starvation on empty ring -> 100% zero silence
    static int16_t starve_buf[256 * 2];
    memset(starve_buf, 0x5A, sizeof(starve_buf));
    int starve_rc = port_audio_callback_pull(&sys, starve_buf, 256u);
    uint32_t starve_nonzero = 0;
    for (int i = 0; i < 256 * 2; i++) {
        if (starve_buf[i] != 0) {
            starve_nonzero++;
        }
    }

    // 5. Test suspend drain (push aux frames -> suspend drains -> callback pulls silence -> resume)
    static int16_t aux_dummy[128 * 2];
    for (int i = 0; i < 128 * 2; i++) {
        aux_dummy[i] = 4096;
    }
    port_audio_push_aux_stereo(&sys, aux_dummy, 128u);
    port_audio_mix_frames(&sys, 128u);
    port_audio_suspend(&sys);
    bool drained_ok = (sys.ring_count == 0u && sys.aux_count == 0u);
    int susp_rc = port_audio_callback_pull(&sys, starve_buf, 128u);
    uint32_t susp_nonzero = 0;
    for (int i = 0; i < 128 * 2; i++) {
        if (starve_buf[i] != 0) {
            susp_nonzero++;
        }
    }
    port_audio_resume(&sys);

#ifdef __PSP__
    if (use_psp_hw && sys.device_open && sys.hw_channel_reserved != 0) {
        static int16_t __attribute__((aligned(64))) hw_out[PORT_AUDIO_FRAME_SAMPLES * 2];
        memcpy(hw_out, pulled, sizeof(hw_out));
        sceAudioSRCOutputBlocking(0x2000, hw_out);
    }
#endif

    bool timing_ok = (left_done_at_10ms && right_alive_at_10ms && both_done_at_20ms &&
                      l_only_energy > r_leak_0 * 10u && conc_l_energy > 0u &&
                      conc_r_energy > 0u && r_only_energy > 0u && tail_nonzero == 0u &&
                      pull_rc == PORT_AUDIO_ERR_UNDERFLOW);
    bool guard_ok = (inv_safe && loop_stopped && starve_rc == PORT_AUDIO_ERR_UNDERFLOW &&
                     starve_nonzero == 0u && drained_ok && susp_rc == PORT_AUDIO_ERR_UNDERFLOW &&
                     susp_nonzero == 0u);

    uint32_t opens = sys.counts.opens;
    uint32_t reopens = sys.counts.reopens;
    uint32_t invc = sys.counts.invalid_handle_calls;
    uint32_t und = sys.counts.underflow_events;
    uint32_t usil = sys.counts.underflow_silence_frames;
    uint32_t sdr = sys.counts.suspend_drains;

    port_audio_shutdown(&sys);

    if (!timing_ok || !guard_ok) {
        snprintf(out_buf, out_cap,
                 "AUDIO_ERR: timing=%d guard=%d l=%u rl=%u cl=%u cr=%u r=%u tnz=%u snz=%u dnz=%u "
                 "ld=%d ra=%d bd=%d\n",
                 (int)timing_ok, (int)guard_ok, (unsigned)l_only_energy, (unsigned)r_leak_0,
                 (unsigned)conc_l_energy, (unsigned)conc_r_energy, (unsigned)r_only_energy,
                 (unsigned)tail_nonzero, (unsigned)starve_nonzero, (unsigned)susp_nonzero,
                 (int)left_done_at_10ms, (int)right_alive_at_10ms, (int)both_done_at_20ms);
        return -6;
    }

    int w = snprintf(
        out_buf, out_cap,
        "AUDIO_TIMING: l=%u rl=%u conc=%u/%u r=%u crc=0x%08x\n"
        "AUDIO_CTRL: open=%u reopen=%u inv=%u und=%u sil=%u drain=%u\n",
        (unsigned)l_only_energy, (unsigned)r_leak_0, (unsigned)conc_l_energy,
        (unsigned)conc_r_energy, (unsigned)r_only_energy, (unsigned)audio_crc, (unsigned)opens,
        (unsigned)reopens, (unsigned)invc, (unsigned)und, (unsigned)usil, (unsigned)sdr);
    if (w < 0 || (size_t)w >= out_cap) {
        return -7;
    }
    return 0;
}

#ifdef SHOCKOLATE_AUDIO_HOST_MAIN
int main(void) {
    char buf[1024];
    int rc = port_audio_run_self_test(false, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "AUDIO_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sAUDIO_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
