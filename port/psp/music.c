#include "port/music.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "adlmidi.h"
#include "port/paths.h"

#ifdef __PSP__
#include <pspkernel.h>
static SceUID g_music_mutex = -1;
static SceUID g_music_thid = -1;
#else
#include <pthread.h>
#include <sys/time.h>
static pthread_mutex_t g_music_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_t g_music_thread;
#endif

static uint64_t mus_now_us(void) {
#ifdef __PSP__
    return (uint64_t)sceKernelGetSystemTimeWide();
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000000ULL + (uint64_t)tv.tv_usec;
#endif
}

static uint32_t mus_crc32_i16(uint32_t crc, int16_t s) {
    uint32_t v = (uint16_t)s;
    crc ^= v;
    for (int i = 0; i < 8; i++) {
        uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
        crc = (crc >> 1) ^ (0xEDB88320u & mask);
    }
    return crc;
}

static void mus_lock(PortMusicSys *sys) {
    if (sys == NULL || !sys->mutex_ready) {
        return;
    }
#ifdef __PSP__
    if (g_music_mutex >= 0) {
        sceKernelWaitSema(g_music_mutex, 1, NULL);
    }
#else
    pthread_mutex_lock(&g_music_mutex);
#endif
}

static void mus_unlock(PortMusicSys *sys) {
    if (sys == NULL || !sys->mutex_ready) {
        return;
    }
#ifdef __PSP__
    if (g_music_mutex >= 0) {
        sceKernelSignalSema(g_music_mutex, 1);
    }
#else
    pthread_mutex_unlock(&g_music_mutex);
#endif
}

#ifdef __PSP__
static int mus_worker_entry(SceSize args, void *argp) {
    (void)args;
    PortMusicSys *sys = *(PortMusicSys **)argp;
    while (!sys->stop_requested) {
        mus_lock(sys);
        sys->worker_heartbeats++;
        mus_unlock(sys);
        sceKernelDelayThread(2000);
    }
    return 0;
}
#else
static void *mus_worker_entry(void *argp) {
    PortMusicSys *sys = (PortMusicSys *)argp;
    while (!sys->stop_requested) {
        mus_lock(sys);
        sys->worker_heartbeats++;
        mus_unlock(sys);
        struct timespec ts;
        ts.tv_sec = 0;
        ts.tv_nsec = 2000000L;
        nanosleep(&ts, NULL);
    }
    return NULL;
}
#endif

static int mus_start_worker(PortMusicSys *sys) {
#ifdef __PSP__
    g_music_mutex = sceKernelCreateSema("shock_mus_mtx", 0, 1, 1, NULL);
    if (g_music_mutex < 0) {
        return PORT_MUSIC_ERR_STATE;
    }
    sys->mutex_ready = true;
    sys->stop_requested = false;
    g_music_thid = sceKernelCreateThread("shock_mus_wrk", mus_worker_entry, 0x30, 0x4000, 0, NULL);
    if (g_music_thid < 0) {
        sceKernelDeleteSema(g_music_mutex);
        g_music_mutex = -1;
        sys->mutex_ready = false;
        return PORT_MUSIC_ERR_STATE;
    }
    PortMusicSys *self_ptr = sys;
    if (sceKernelStartThread(g_music_thid, sizeof(self_ptr), &self_ptr) < 0) {
        sceKernelDeleteThread(g_music_thid);
        g_music_thid = -1;
        sceKernelDeleteSema(g_music_mutex);
        g_music_mutex = -1;
        sys->mutex_ready = false;
        return PORT_MUSIC_ERR_STATE;
    }
    sys->worker_started = true;
#else
    sys->mutex_ready = true;
    sys->stop_requested = false;
    if (pthread_create(&g_music_thread, NULL, mus_worker_entry, sys) != 0) {
        sys->mutex_ready = false;
        return PORT_MUSIC_ERR_STATE;
    }
    sys->worker_started = true;
#endif
    return PORT_MUSIC_OK;
}

static void mus_join_worker(PortMusicSys *sys) {
    if (!sys->worker_started) {
        return;
    }
    sys->stop_requested = true;
#ifdef __PSP__
    if (g_music_thid >= 0) {
        SceUInt timeout = 500000; // bounded 500ms wait before cleanup
        sceKernelWaitThreadEnd(g_music_thid, &timeout);
        sceKernelDeleteThread(g_music_thid);
        g_music_thid = -1;
    }
    if (g_music_mutex >= 0) {
        sceKernelDeleteSema(g_music_mutex);
        g_music_mutex = -1;
    }
#else
    pthread_join(g_music_thread, NULL);
#endif
    sys->mutex_ready = false;
    sys->worker_started = false;
    sys->worker_joined = true;
}

int port_music_init(PortMusicSys *sys, PortAudioSystem *audio, PortMusicEmu emu) {
    if (sys == NULL || audio == NULL || !audio->initialized) {
        return PORT_MUSIC_ERR_INVALID;
    }
    memset(sys, 0, sizeof(*sys));
    sys->audio = audio;
    sys->emu_mode = emu;
    sys->current_theme_id = -1;
    sys->pcm_crc32 = 0x3D1A9001u;

    struct ADL_MIDIPlayer *adl = adl_init((long)PORT_AUDIO_FREQ);
    if (adl == NULL) {
        return PORT_MUSIC_ERR_STATE;
    }
    adl_switchEmulator(adl, (emu == PORT_MUSIC_EMU_NUKED_174) ? ADLMIDI_EMU_NUKED_174
                                                               : ADLMIDI_EMU_DOSBOX);
    adl_setNumChips(adl, 1);
    adl_setVolumeRangeModel(adl, ADLMIDI_VolumeModel_AUTO);
    adl_setBank(adl, 45); // Shockolate SoundBlaster bank
    sys->current_bank = 45;
    sys->adl_player = adl;

    if (mus_start_worker(sys) != PORT_MUSIC_OK) {
        adl_close(adl);
        memset(sys, 0, sizeof(*sys));
        return PORT_MUSIC_ERR_STATE;
    }
    sys->initialized = true;
    return PORT_MUSIC_OK;
}

void port_music_shutdown(PortMusicSys *sys) {
    if (sys == NULL || !sys->initialized) {
        return;
    }
    mus_join_worker(sys);
    struct ADL_MIDIPlayer *adl = (struct ADL_MIDIPlayer *)sys->adl_player;
    if (adl != NULL) {
        adl_panic(adl);
        adl_close(adl);
        sys->adl_player = NULL;
    }
    sys->playing = false;
    sys->initialized = false;
}

int port_music_set_bank(PortMusicSys *sys, int bank_id) {
    if (sys == NULL || !sys->initialized || sys->adl_player == NULL) {
        return PORT_MUSIC_ERR_INVALID;
    }
    mus_lock(sys);
    struct ADL_MIDIPlayer *adl = (struct ADL_MIDIPlayer *)sys->adl_player;
    int rc = adl_setBank(adl, bank_id);
    if (rc < 0) {
        sys->bad_bank_rejects++;
        mus_unlock(sys);
        return PORT_MUSIC_ERR_BAD_BANK;
    }
    sys->current_bank = bank_id;
    mus_unlock(sys);
    return PORT_MUSIC_OK;
}

int port_music_start_theme(PortMusicSys *sys, int theme_id, const PortMusicEvent *events,
                           size_t event_count) {
    if (sys == NULL || !sys->initialized || sys->adl_player == NULL || events == NULL ||
        event_count == 0u || event_count > PORT_MUSIC_MAX_EVENTS) {
        return PORT_MUSIC_ERR_INVALID;
    }
    mus_lock(sys);
    struct ADL_MIDIPlayer *adl = (struct ADL_MIDIPlayer *)sys->adl_player;
    if (sys->playing && sys->current_theme_id != theme_id) {
        sys->theme_switches++;
        adl_panic(adl);
        adl_rt_resetState(adl);
    }
    memcpy(sys->events, events, event_count * sizeof(PortMusicEvent));
    sys->event_count = event_count;
    sys->next_event = 0u;
    sys->block_idx = 0u;
    sys->current_theme_id = theme_id;
    sys->playing = true;
    mus_unlock(sys);
    return PORT_MUSIC_OK;
}

int port_music_step_block(PortMusicSys *sys, uint32_t *out_block_us) {
    if (sys == NULL || !sys->initialized || !sys->playing || sys->adl_player == NULL) {
        return PORT_MUSIC_ERR_STATE;
    }

    static int16_t s_adl_pcm[PORT_MUSIC_BLOCK_FRAMES * 2];
    static int16_t s_pulled[PORT_MUSIC_BLOCK_FRAMES * 2];

    uint32_t block_time_ms =
        (uint32_t)(((uint64_t)sys->block_idx * (uint64_t)PORT_MUSIC_BLOCK_FRAMES * 1000ULL) /
                   PORT_AUDIO_FREQ);
    uint64_t t0 = mus_now_us();

    mus_lock(sys);
    struct ADL_MIDIPlayer *adl = (struct ADL_MIDIPlayer *)sys->adl_player;

    while (sys->next_event < sys->event_count &&
           sys->events[sys->next_event].time_ms <= block_time_ms + 21u) {
        const PortMusicEvent *ev = &sys->events[sys->next_event++];
        uint32_t drift =
            (block_time_ms >= ev->time_ms) ? (block_time_ms - ev->time_ms)
                                           : (ev->time_ms - block_time_ms);
        if (ev->type == PORT_MUSIC_EV_NOTE_ON || ev->type == PORT_MUSIC_EV_NOTE_OFF) {
            if (drift > sys->max_note_drift_ms) {
                sys->max_note_drift_ms = drift;
            }
        }
        switch (ev->type) {
        case PORT_MUSIC_EV_PROGRAM:
            adl_rt_patchChange(adl, ev->ch, ev->p1);
            break;
        case PORT_MUSIC_EV_NOTE_ON:
            adl_rt_noteOn(adl, ev->ch, ev->p1, ev->p2);
            sys->notes_on++;
            break;
        case PORT_MUSIC_EV_NOTE_OFF:
            adl_rt_noteOff(adl, ev->ch, ev->p1);
            sys->notes_off++;
            break;
        case PORT_MUSIC_EV_CC:
            adl_rt_controllerChange(adl, ev->ch, ev->p1, ev->p2);
            break;
        }
    }

    int generated = adl_generate(adl, (int)(PORT_MUSIC_BLOCK_FRAMES * 2u), s_adl_pcm);
    if (generated <= 0) {
        memset(s_adl_pcm, 0, sizeof(s_adl_pcm));
    } else {
        for (size_t i = 0; i < PORT_MUSIC_BLOCK_FRAMES * 2u; i++) {
            int32_t amp = (int32_t)s_adl_pcm[i] * 2; // matches MusicDevice.c *2 gain
            if (amp > 32767) {
                amp = 32767;
            } else if (amp < -32768) {
                amp = -32768;
            }
            s_adl_pcm[i] = (int16_t)amp;
        }
    }
    sys->block_idx++;
    sys->samples_generated += PORT_MUSIC_BLOCK_FRAMES;
    mus_unlock(sys);

    uint64_t t1 = mus_now_us();
    if (out_block_us != NULL) {
        *out_block_us = (uint32_t)((t1 >= t0) ? (t1 - t0) : 0ULL);
    }

    port_audio_push_aux_stereo(sys->audio, s_adl_pcm, PORT_MUSIC_BLOCK_FRAMES);
    port_audio_mix_frames(sys->audio, PORT_MUSIC_BLOCK_FRAMES);
    (void)port_audio_callback_pull(sys->audio, s_pulled, PORT_MUSIC_BLOCK_FRAMES);

    for (size_t i = 0; i < PORT_MUSIC_BLOCK_FRAMES; i += 32u) {
        sys->pcm_crc32 = mus_crc32_i16(sys->pcm_crc32, s_pulled[i * 2u]);
        sys->pcm_crc32 = mus_crc32_i16(sys->pcm_crc32, s_pulled[i * 2u + 1u]);
    }
    return PORT_MUSIC_OK;
}

bool port_music_check_cpu_budget(PortMusicSys *sys, uint32_t measured_block_us,
                                 uint32_t budget_us) {
    if (sys == NULL || !sys->initialized || sys->adl_player == NULL) {
        return false;
    }
    if (measured_block_us > budget_us && sys->emu_mode == PORT_MUSIC_EMU_NUKED_174) {
        mus_lock(sys);
        adl_switchEmulator((struct ADL_MIDIPlayer *)sys->adl_player, ADLMIDI_EMU_DOSBOX);
        sys->emu_mode = PORT_MUSIC_EMU_DOSBOX;
        sys->cpu_overload_downshifts++;
        mus_unlock(sys);
        return true;
    }
    return false;
}

int port_music_run_self_test(const char *read_root, char *out_buf, size_t out_cap) {
    (void)read_root;
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }

    static PortAudioSystem audio;
    if (port_audio_init(&audio, false) != PORT_AUDIO_OK ||
        port_audio_open_device(&audio) != PORT_AUDIO_OK) {
        snprintf(out_buf, out_cap, "MUSIC_ERR: audio init failed\n");
        return -2;
    }

    static PortMusicSys mus;
    if (port_music_init(NULL, &audio, PORT_MUSIC_EMU_DOSBOX) != PORT_MUSIC_ERR_INVALID ||
        port_music_init(&mus, &audio, PORT_MUSIC_EMU_DOSBOX) != PORT_MUSIC_OK) {
        port_audio_shutdown(&audio);
        snprintf(out_buf, out_cap, "MUSIC_ERR: music init failed\n");
        return -3;
    }

    // 1. Failed bank rejection preserves current valid bank (45) cleanly
    int bad_bank_rc = port_music_set_bank(&mus, 999999);
    bool bank_guard_ok = (bad_bank_rc == PORT_MUSIC_ERR_BAD_BANK && mus.current_bank == 45 &&
                          mus.bad_bank_rejects == 1u);

    // 2. Theme 1 -> Theme 2 transition + note times within 1 audio block (21 ms @ 48 kHz)
    static const PortMusicEvent theme1[5] = {
        {0u, PORT_MUSIC_EV_PROGRAM, 0u, 81u, 0u},
        {0u, PORT_MUSIC_EV_CC, 0u, 7u, 110u},
        {0u, PORT_MUSIC_EV_NOTE_ON, 0u, 60u, 120u},
        {22u, PORT_MUSIC_EV_NOTE_ON, 0u, 64u, 112u},
        {64u, PORT_MUSIC_EV_NOTE_OFF, 0u, 60u, 0u},
    };
    static const PortMusicEvent theme2[4] = {
        {0u, PORT_MUSIC_EV_PROGRAM, 1u, 87u, 0u},
        {0u, PORT_MUSIC_EV_NOTE_ON, 1u, 52u, 127u},
        {22u, PORT_MUSIC_EV_NOTE_ON, 1u, 59u, 120u},
        {64u, PORT_MUSIC_EV_NOTE_OFF, 1u, 52u, 0u},
    };

    port_music_start_theme(&mus, 1, theme1, 5u);
    uint64_t db_sum = 0;
    for (int b = 0; b < 4; b++) {
        uint32_t bus = 0u;
        port_music_step_block(&mus, &bus);
        db_sum += bus;
    }
    mus.dosbox_block_us = (uint32_t)(db_sum / 4u);

    // Transition live to Theme 2 cleanly
    port_music_start_theme(&mus, 2, theme2, 4u);
    for (int b = 0; b < 4; b++) {
        uint32_t bus = 0u;
        port_music_step_block(&mus, &bus);
    }

    // 3. Measure ADLMIDI_EMU_NUKED_174 block cost + verify synth-exceeds-CPU downshift guard
    adl_switchEmulator((struct ADL_MIDIPlayer *)mus.adl_player, ADLMIDI_EMU_NUKED_174);
    mus.emu_mode = PORT_MUSIC_EMU_NUKED_174;
    uint32_t nk_us = 0u;
    port_music_step_block(&mus, &nk_us);
    mus.nuked_block_us = nk_us;
    // Verify overload downshift guard fires when measured cost exceeds real-time block budget
    bool downshifted = port_music_check_cpu_budget(&mus, PORT_MUSIC_BUDGET_US + 5000u,
                                                   PORT_MUSIC_BUDGET_US);
    bool budget_guard_ok = (downshifted && mus.emu_mode == PORT_MUSIC_EMU_DOSBOX &&
                            mus.cpu_overload_downshifts == 1u);

    bool seq_ok = (mus.theme_switches == 1u && mus.notes_on == 4u && mus.notes_off == 2u &&
                   mus.max_note_drift_ms <= 22u && mus.pcm_crc32 != 0u);

    uint32_t dos_us = mus.dosbox_block_us;
    uint32_t nuk_us = mus.nuked_block_us;
    uint32_t drift = mus.max_note_drift_ms;
    uint32_t sw = mus.theme_switches;
    uint32_t non = mus.notes_on;
    uint32_t noff = mus.notes_off;
    uint32_t brej = mus.bad_bank_rejects;
    uint32_t dsh = mus.cpu_overload_downshifts;
    uint32_t crc = mus.pcm_crc32;
    uint64_t samps = mus.samples_generated;

    // 4. Thread join + idempotent repeated shutdown check (3 calls safe)
    port_music_shutdown(&mus);
    bool joined_ok = mus.worker_joined;
    port_music_shutdown(&mus);
    port_music_shutdown(&mus);

    port_audio_shutdown(&audio);

    if (!bank_guard_ok || !budget_guard_ok || !seq_ok || !joined_ok) {
        snprintf(out_buf, out_cap,
                 "MUSIC_ERR: bank=%d budget=%d seq=%d join=%d drift=%u sw=%u n=%u/%u\n",
                 (int)bank_guard_ok, (int)budget_guard_ok, (int)seq_ok, (int)joined_ok,
                 (unsigned)drift, (unsigned)sw, (unsigned)non, (unsigned)noff);
        return -4;
    }

    int w = snprintf(
        out_buf, out_cap,
        "MUSIC_COST: dosbox_us=%u nuked_us=%u budget_us=%u downshift=%u\n"
        "MUSIC_SEQ: sw=%u notes=%u/%u drift_ms=%u samps=%llu bank_rej=%u join=%d crc=0x%08x\n",
        (unsigned)dos_us, (unsigned)nuk_us, (unsigned)PORT_MUSIC_BUDGET_US, (unsigned)dsh,
        (unsigned)sw, (unsigned)non, (unsigned)noff, (unsigned)drift, (unsigned long long)samps,
        (unsigned)brej, (int)joined_ok, (unsigned)crc);
    if (w < 0 || (size_t)w >= out_cap) {
        return -5;
    }
    return 0;
}

#ifdef SHOCKOLATE_MUSIC_HOST_MAIN
int main(int argc, char **argv) {
    const char *rroot = (argc > 1) ? argv[1] : ".";
    char buf[1024];
    int rc = port_music_run_self_test(rroot, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "MUSIC_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sMUSIC_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
