#include "port/stream.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t st_crc32_u32(uint32_t crc, uint32_t v) {
    crc ^= v;
    for (int i = 0; i < 8; i++) {
        uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
        crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
    return crc;
}

static void st_release_all_buffers(PortStreamPlayer *st) {
    for (size_t i = 0; i < PORT_STREAM_MAX_CHUNKS; i++) {
        if (st->chunks[i].in_use) {
            memset(&st->chunks[i], 0, sizeof(st->chunks[i]));
        }
    }
    st->chunk_head = 0u;
    st->chunk_tail = 0u;
    st->chunk_count = 0u;
    st->active_buffers = 0u;
    st->frame_count = 0u;
    st->next_frame_idx = 0u;
}

static void st_restore_palette(PortStreamPlayer *st) {
    if (st->canvas != NULL && st->has_saved_palette) {
        st->canvas->palette = st->saved_palette;
        st->canvas->palette.use_cutscene_palette = false;
        st->canvas->palette.generation++;
        st->has_saved_palette = false;
        st->palette_restores++;
        st->trace_crc = st_crc32_u32(st->trace_crc, 0x9A1E5701u);
    }
}

static void st_abort_and_cleanup(PortStreamPlayer *st, bool skipped) {
    st_release_all_buffers(st);
    st_restore_palette(st);
    if (st->audio != NULL && st->audio->initialized && st->audio->device_open) {
        // Clear pending aux stream frames cleanly
        st->audio->aux_read = 0u;
        st->audio->aux_write = 0u;
        st->audio->aux_count = 0u;
        st->audio->ring_read = 0u;
        st->audio->ring_write = 0u;
        st->audio->ring_count = 0u;
    }
    st->active = false;
    st->paused = false;
    st->skipped = skipped;
    st->kind = PORT_STREAM_NONE;
}

int port_stream_init(PortStreamPlayer *st, PortAudioSystem *audio, PortCanvas *canvas) {
    if (st == NULL || audio == NULL || canvas == NULL || !audio->initialized ||
        !canvas->initialized) {
        return PORT_STREAM_ERR_INVALID;
    }
    memset(st, 0, sizeof(*st));
    st->audio = audio;
    st->canvas = canvas;
    st->volume = 100u;
    st->trace_crc = 0xC075CE00u;
    st->initialized = true;
    return PORT_STREAM_OK;
}

void port_stream_shutdown(PortStreamPlayer *st) {
    if (st == NULL || !st->initialized) {
        return;
    }
    st_abort_and_cleanup(st, false);
    memset(st, 0, sizeof(*st));
}

int port_stream_start_cutscene(PortStreamPlayer *st, uint32_t src_rate, uint32_t frame_period_ms,
                               const uint8_t init_pal_rgb[256 * 3]) {
    if (st == NULL || !st->initialized || src_rate == 0u || frame_period_ms == 0u ||
        init_pal_rgb == NULL) {
        return PORT_STREAM_ERR_INVALID;
    }
    st_abort_and_cleanup(st, false);

    st->saved_palette = st->canvas->palette;
    st->has_saved_palette = true;
    port_canvas_set_palette(st->canvas, 0, 256, init_pal_rgb, true);
    st->palette_updates++;

    st->kind = PORT_STREAM_CUTSCENE;
    st->src_rate = src_rate;
    st->frame_period_ms = frame_period_ms;
    st->volume = 100u;
    st->resamp_phase_q16 = 0u;
    st->prev_sample = 0;
    st->samples_rendered_48k = 0u;
    st->sample_clock_ms = 0u;
    st->eof_reached = false;
    st->skipped = false;
    st->frames_presented = 0u;
    st->max_drift_frames = 0u;
    st->active = true;
    return PORT_STREAM_OK;
}

int port_stream_start_audiolog(PortStreamPlayer *st, uint32_t src_rate, uint8_t volume) {
    if (st == NULL || !st->initialized || src_rate == 0u) {
        return PORT_STREAM_ERR_INVALID;
    }
    st_abort_and_cleanup(st, false);
    st->kind = PORT_STREAM_AUDIOLOG;
    st->src_rate = src_rate;
    st->frame_period_ms = 67u;
    st->volume = (volume > 100u) ? 100u : volume;
    st->resamp_phase_q16 = 0u;
    st->prev_sample = 0;
    st->samples_rendered_48k = 0u;
    st->sample_clock_ms = 0u;
    st->eof_reached = false;
    st->skipped = false;
    st->frames_presented = 0u;
    st->max_drift_frames = 0u;
    st->active = true;
    return PORT_STREAM_OK;
}

int port_stream_add_frame(PortStreamPlayer *st, uint64_t pts_ms, uint8_t fill_color,
                          uint8_t pal_index, uint8_t pal_count, const uint8_t *pal_rgb) {
    if (st == NULL || !st->initialized || !st->active || st->kind != PORT_STREAM_CUTSCENE) {
        return PORT_STREAM_ERR_STATE;
    }
    if (st->frame_count >= PORT_STREAM_MAX_FRAMES) {
        return PORT_STREAM_ERR_FULL;
    }
    if (pal_count > 0u && (pal_rgb == NULL || (uint32_t)pal_index + (uint32_t)pal_count > 256u)) {
        return PORT_STREAM_ERR_INVALID;
    }
    PortStreamFrameDesc *fd = &st->frames[st->frame_count++];
    memset(fd, 0, sizeof(*fd));
    fd->pts_ms = pts_ms;
    fd->fill_color = fill_color;
    fd->pal_index = pal_index;
    fd->pal_count = pal_count;
    if (pal_count > 0u) {
        memcpy(fd->pal_rgb, pal_rgb, (size_t)pal_count * 3u);
    }
    return PORT_STREAM_OK;
}

int port_stream_push_audio_chunk(PortStreamPlayer *st, const uint8_t *u8_pcm, size_t declared_len,
                                 size_t actual_len) {
    if (st == NULL || !st->initialized || !st->active || u8_pcm == NULL || declared_len == 0u ||
        declared_len > PORT_STREAM_CHUNK_MAX_BYTES) {
        return PORT_STREAM_ERR_INVALID;
    }
    // Truncated movie/speech input must release buffers & restore palette cleanly
    if (actual_len < declared_len) {
        st_abort_and_cleanup(st, false);
        return PORT_STREAM_ERR_TRUNCATED;
    }
    if (st->chunk_count >= PORT_STREAM_MAX_CHUNKS) {
        return PORT_STREAM_ERR_FULL;
    }
    PortStreamChunk *ch = &st->chunks[st->chunk_tail];
    ch->in_use = true;
    ch->declared_len = declared_len;
    ch->actual_len = actual_len;
    ch->cursor = 0u;
    memcpy(ch->data, u8_pcm, actual_len);
    st->chunk_tail = (st->chunk_tail + 1u) % PORT_STREAM_MAX_CHUNKS;
    st->chunk_count++;
    st->active_buffers++;
    st->total_chunks_pushed++;
    return PORT_STREAM_OK;
}

void port_stream_set_paused(PortStreamPlayer *st, bool paused) {
    if (st == NULL || !st->initialized || !st->active) {
        return;
    }
    st->paused = paused;
    if (paused) {
        port_audio_suspend(st->audio);
    } else {
        port_audio_resume(st->audio);
    }
}

void port_stream_skip(PortStreamPlayer *st) {
    if (st == NULL || !st->initialized || !st->active) {
        return;
    }
    st_abort_and_cleanup(st, true);
}

static bool st_pop_u8_sample(PortStreamPlayer *st, int16_t *out_s16) {
    while (st->chunk_count > 0u) {
        PortStreamChunk *ch = &st->chunks[st->chunk_head];
        if (ch->cursor < ch->actual_len) {
            int32_t centered = (int32_t)ch->data[ch->cursor++] - 128;
            int32_t scaled = (centered * 256 * (int32_t)st->volume) / 100;
            *out_s16 = (int16_t)scaled;
            return true;
        }
        memset(ch, 0, sizeof(*ch));
        st->chunk_head = (st->chunk_head + 1u) % PORT_STREAM_MAX_CHUNKS;
        st->chunk_count--;
        if (st->active_buffers > 0u) {
            st->active_buffers--;
        }
    }
    return false;
}

int port_stream_step(PortStreamPlayer *st, size_t audio_frames_to_pull, bool present_on_ge,
                     uint32_t *out_pres_crc) {
    if (st == NULL || !st->initialized || !st->active) {
        return PORT_STREAM_ERR_STATE;
    }
    if (audio_frames_to_pull == 0u || audio_frames_to_pull > PORT_AUDIO_FRAME_SAMPLES) {
        return PORT_STREAM_ERR_INVALID;
    }

    if (st->paused) {
        static int16_t s_pause_buf[PORT_AUDIO_FRAME_SAMPLES * 2];
        (void)port_audio_callback_pull(st->audio, s_pause_buf, audio_frames_to_pull);
        return PORT_STREAM_OK;
    }

    // 1. Stream bounded audio chunks into the shared M21 sink (linearly resampled to 48 kHz stereo)
    static int16_t s_aux_stereo[PORT_AUDIO_FRAME_SAMPLES * 2];
    static int16_t s_pulled[PORT_AUDIO_FRAME_SAMPLES * 2];
    size_t produced = 0u;
    uint32_t step_q16 = (uint32_t)(((uint64_t)st->src_rate << 16) / PORT_AUDIO_FREQ);
    if (step_q16 == 0u) {
        step_q16 = 1u;
    }

    while (produced < audio_frames_to_pull) {
        if (st->resamp_phase_q16 >= 65536u || st->samples_rendered_48k == 0u) {
            uint32_t adv = st->resamp_phase_q16 >> 16;
            st->resamp_phase_q16 &= 0xFFFFu;
            if (adv == 0u && st->samples_rendered_48k == 0u) {
                adv = 1u;
            }
            for (uint32_t a = 0u; a < adv; a++) {
                int16_t nxt = 0;
                if (!st_pop_u8_sample(st, &nxt)) {
                    break;
                }
                st->prev_sample = nxt;
            }
        }
        s_aux_stereo[produced * 2u] = st->prev_sample;
        s_aux_stereo[produced * 2u + 1u] = st->prev_sample;
        st->resamp_phase_q16 += step_q16;
        produced++;
    }

    port_audio_push_aux_stereo(st->audio, s_aux_stereo, produced);
    port_audio_mix_frames(st->audio, produced);
    (void)port_audio_callback_pull(st->audio, s_pulled, produced);

    st->samples_rendered_48k += produced;
    st->sample_clock_ms = (st->samples_rendered_48k * 1000ULL) / PORT_AUDIO_FREQ;
    for (size_t i = 0; i < produced; i += 64u) {
        st->trace_crc = st_crc32_u32(st->trace_crc, (uint32_t)(uint16_t)s_pulled[i * 2u]);
    }

    // 2. Drive palette + video frames strictly against sample clock (<= 1 frame A/V drift)
    if (st->kind == PORT_STREAM_CUTSCENE) {
        while (st->next_frame_idx < st->frame_count &&
               st->frames[st->next_frame_idx].pts_ms <= st->sample_clock_ms) {
            const PortStreamFrameDesc *fd = &st->frames[st->next_frame_idx];
            if (fd->pal_count > 0u) {
                port_canvas_set_palette(st->canvas, fd->pal_index, fd->pal_count, fd->pal_rgb,
                                        true);
                st->palette_updates++;
            }
            port_canvas_clear(st->canvas, fd->fill_color);
            st->frames_presented++;

            uint64_t diff_ms = (st->sample_clock_ms >= fd->pts_ms)
                                   ? (st->sample_clock_ms - fd->pts_ms)
                                   : (fd->pts_ms - st->sample_clock_ms);
            uint32_t drift_f = (uint32_t)(diff_ms / st->frame_period_ms);
            if (drift_f > st->max_drift_frames) {
                st->max_drift_frames = drift_f;
            }
            st->next_frame_idx++;

            PortIndexedFrame pf;
            PortFrameStats fstats;
            memset(&fstats, 0, sizeof(fstats));
            if (port_canvas_to_frame(st->canvas, &pf) == 0 &&
                port_present_frame(&pf, &st->canvas->palette, false, &fstats) == PORT_FRAME_OK) {
                if (out_pres_crc != NULL) {
                    (void)present_on_ge;
                    *out_pres_crc = fstats.indexed_crc32;
                }
            }
        }
    }

    // 3. Complete EOF cleanup when all chunks & scheduled frames finish
    bool audio_done = (st->chunk_count == 0u);
    bool frames_done = (st->kind != PORT_STREAM_CUTSCENE) || (st->next_frame_idx >= st->frame_count);
    if (audio_done && frames_done) {
        st_abort_and_cleanup(st, false);
        st->eof_reached = true;
    }
    return PORT_STREAM_OK;
}

static void st_fill_u8_tone(uint8_t *buf, size_t n, uint8_t amp, uint32_t period) {
    for (size_t i = 0; i < n; i++) {
        buf[i] = ((i % period) < (period / 2u)) ? (uint8_t)(128u + amp) : (uint8_t)(128u - amp);
    }
}

int port_stream_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }

    static uint8_t s_st_pixels[320 * 200];
    PortCanvas cnv;
    if (port_canvas_init(&cnv, 320, 200, 320, s_st_pixels, sizeof(s_st_pixels)) != 0) {
        snprintf(out_buf, out_cap, "STREAM_ERR: canvas init failed\n");
        return -2;
    }
    if (port_present_init(present_on_ge) != PORT_FRAME_OK) {
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "STREAM_ERR: present init failed\n");
        return -3;
    }
    static PortAudioSystem audio;
    if (port_audio_init(&audio, false) != PORT_AUDIO_OK ||
        port_audio_open_device(&audio) != PORT_AUDIO_OK) {
        port_present_shutdown();
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "STREAM_ERR: audio init failed\n");
        return -4;
    }

    static PortStreamPlayer st;
    if (port_stream_init(NULL, &audio, &cnv) != PORT_STREAM_ERR_INVALID ||
        port_stream_init(&st, &audio, &cnv) != PORT_STREAM_OK) {
        port_audio_shutdown(&audio);
        port_present_shutdown();
        port_canvas_shutdown(&cnv);
        snprintf(out_buf, out_cap, "STREAM_ERR: init guard failed\n");
        return -5;
    }

    // Seed original gameplay palette
    static uint8_t orig_pal[256 * 3];
    static uint8_t intro_pal[256 * 3];
    for (int i = 0; i < 256; i++) {
        orig_pal[i * 3 + 0] = (uint8_t)i;
        orig_pal[i * 3 + 1] = (uint8_t)(i / 2);
        orig_pal[i * 3 + 2] = (uint8_t)(255 - i);
        intro_pal[i * 3 + 0] = (uint8_t)(255 - i);
        intro_pal[i * 3 + 1] = (uint8_t)i;
        intro_pal[i * 3 + 2] = (uint8_t)(i / 3);
    }
    port_canvas_set_palette(&cnv, 0, 256, orig_pal, false);
    uint32_t orig_pal_crc = port_frame_crc32(cnv.palette.abgr, sizeof(cnv.palette.abgr));

    static uint8_t pcm_chunk[8192];
    st_fill_u8_tone(pcm_chunk, sizeof(pcm_chunk), 40u, 16u);

    // 1. Truncated input test -> must reject (-4), release buffers, and restore original palette
    port_stream_start_cutscene(&st, 11025u, 67u, intro_pal);
    int trunc_rc = port_stream_push_audio_chunk(&st, pcm_chunk, 2048u, 512u);
    uint32_t after_trunc_crc = port_frame_crc32(cnv.palette.abgr, sizeof(cnv.palette.abgr));
    bool trunc_ok = (trunc_rc == PORT_STREAM_ERR_TRUNCATED && !st.active &&
                     st.active_buffers == 0u && after_trunc_crc == orig_pal_crc);

    // 2. Full Intro cutscene (10 frames @ ~67 ms = 670 ms total, 11025 Hz U8 audio, pause mid-stream)
    //    670 ms * 11025 Hz = ~7387 U8 samples
    port_stream_start_cutscene(&st, 11025u, 67u, intro_pal);
    uint8_t dyn_pal[3 * 8];
    for (int i = 0; i < 8 * 3; i++) {
        dyn_pal[i] = (uint8_t)(200 - i * 4);
    }
    for (uint32_t f = 0; f < 10u; f++) {
        port_stream_add_frame(&st, (uint64_t)f * 67ULL, (uint8_t)(16u + f * 8u), 16u,
                              (f == 4u) ? 8u : 0u, (f == 4u) ? dyn_pal : NULL);
    }
    port_stream_push_audio_chunk(&st, pcm_chunk, 7387u, 7387u);

    uint32_t intro_pres_crc = 0u;
    // Step ~335 ms (16 calls * 1024 samples @ 48kHz = 341 ms), pause 3 ticks, resume to EOF
    for (int s = 0; s < 16 && st.active; s++) {
        port_stream_step(&st, 1024u, present_on_ge, &intro_pres_crc);
    }
    uint64_t paused_clock = st.sample_clock_ms;
    port_stream_set_paused(&st, true);
    for (int p = 0; p < 3; p++) {
        port_stream_step(&st, 512u, present_on_ge, &intro_pres_crc);
    }
    bool pause_held_clock = (st.sample_clock_ms == paused_clock);
    port_stream_set_paused(&st, false);
    for (int s = 0; s < 24 && st.active; s++) {
        port_stream_step(&st, 1024u, present_on_ge, &intro_pres_crc);
    }

    uint32_t after_intro_crc = port_frame_crc32(cnv.palette.abgr, sizeof(cnv.palette.abgr));
    bool intro_ok = (st.eof_reached && !st.active && st.frames_presented == 10u &&
                     st.max_drift_frames <= 1u && pause_held_clock && st.active_buffers == 0u &&
                     after_intro_crc == orig_pal_crc && !cnv.palette.use_cutscene_palette);
    uint32_t intro_drift = st.max_drift_frames;
    size_t intro_frames = st.frames_presented;

    // 3. Mid-cutscene Skip test -> skip at frame 3 -> releases buffers and restores palette cleanly
    port_stream_start_cutscene(&st, 11025u, 67u, intro_pal);
    for (uint32_t f = 0; f < 8u; f++) {
        port_stream_add_frame(&st, (uint64_t)f * 67ULL, (uint8_t)(32u + f * 4u), 0u, 0u, NULL);
    }
    port_stream_push_audio_chunk(&st, pcm_chunk, 6000u, 6000u);
    for (int s = 0; s < 8 && st.active; s++) {
        port_stream_step(&st, 1024u, present_on_ge, &intro_pres_crc);
    }
    port_stream_skip(&st);
    uint32_t after_skip_crc = port_frame_crc32(cnv.palette.abgr, sizeof(cnv.palette.abgr));
    bool skip_ok = (st.skipped && !st.active && st.active_buffers == 0u &&
                    after_skip_crc == orig_pal_crc && !cnv.palette.use_cutscene_palette);

    // 4. Audiolog speech test (22050 Hz U8 mono, 2 bounded chunks -> same PortAudioSystem sink -> EOF)
    port_stream_start_audiolog(&st, 22050u, 85u);
    port_stream_push_audio_chunk(&st, pcm_chunk, 4410u, 4410u);
    port_stream_push_audio_chunk(&st, pcm_chunk, 4410u, 4410u);
    for (int s = 0; s < 24 && st.active; s++) {
        port_stream_step(&st, 1024u, present_on_ge, NULL);
    }
    bool alog_ok = (st.eof_reached && !st.active && st.active_buffers == 0u &&
                    st.sample_clock_ms >= 380u && st.sample_clock_ms <= 450u);

    uint32_t alog_ms = (uint32_t)st.sample_clock_ms;
    uint32_t pal_upd = st.palette_updates;
    uint32_t pal_res = st.palette_restores;
    uint32_t crc = st.trace_crc;

    port_stream_shutdown(&st);
    port_audio_shutdown(&audio);
    port_present_shutdown();
    port_canvas_shutdown(&cnv);

    if (!trunc_ok || !intro_ok || !skip_ok || !alog_ok || intro_pres_crc == 0u) {
        snprintf(out_buf, out_cap,
                 "STREAM_ERR: trunc=%d intro=%d skip=%d alog=%d frames=%u drift=%u alog_ms=%u "
                 "pres=0x%08x\n",
                 (int)trunc_ok, (int)intro_ok, (int)skip_ok, (int)alog_ok, (unsigned)intro_frames,
                 (unsigned)intro_drift, (unsigned)alog_ms, (unsigned)intro_pres_crc);
        return -6;
    }

    int w = snprintf(
        out_buf, out_cap,
        "STREAM_INTRO: frames=%u drift=%u pause=%d pal=%u/%u pres=0x%08x\n"
        "STREAM_LOG: trunc=%d skip=%d alog_ms=%u bufs=%u crc=0x%08x\n",
        (unsigned)intro_frames, (unsigned)intro_drift, (int)pause_held_clock, (unsigned)pal_upd,
        (unsigned)pal_res, (unsigned)intro_pres_crc, (int)trunc_ok, (int)skip_ok, (unsigned)alog_ms,
        0u, (unsigned)crc);
    if (w < 0 || (size_t)w >= out_cap) {
        return -7;
    }
    return 0;
}

#ifdef SHOCKOLATE_STREAM_HOST_MAIN
int main(void) {
    char buf[1024];
    int rc = port_stream_run_self_test(true, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "STREAM_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sSTREAM_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
