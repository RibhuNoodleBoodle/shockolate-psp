#include <pspaudio.h>
#include <pspthreadman.h>
#include <psptypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SDL.h"
#include "Xmi.h"
#include "MusicDevice.h"
#include "lg.h"

extern SDL_AudioStream *cutscene_audiostream;
extern struct MusicDevice *MusicDev;
extern void AudioStreamCallback(void *userdata, unsigned char *stream, int len);
extern void MusicCallback(void *userdata, Uint8 *stream, int len);
extern FILE *fopen_caseless(const char *path, const char *mode);

#define PSP_MIX_SAMPLES 1024
#define PSP_MIX_RATE 48000
#define AUDIO_RING_BYTES (131072)

struct SDL_mutex {
    SceUID sema;
};

struct SDL_Thread {
    SceUID thid;
};

typedef struct SdlThreadTrampoline {
    SDL_ThreadFunction fn;
    void *data;
} SdlThreadTrampoline;

struct SDL_AudioStream {
    uint16_t src_format;
    uint8_t src_channels;
    int src_rate;
    uint8_t *ring;
    size_t cap;
    size_t rd;
    size_t wr;
    size_t count;
    double src_phase;
    SceUID sema;
};

typedef struct VocVoice {
    bool active;
    uint8_t *pcm_u8;
    size_t len;
    uint32_t src_rate;
    double pos;
    int loops_remaining; // -1 infinite
    snd_digi_parms parms;
} VocVoice;

static snd_digi_parms digi_parms_by_channel[SND_MAX_SAMPLES];
static VocVoice s_voices[SND_MAX_SAMPLES];
static SceUID s_audio_lock = -1;
static SceUID s_audio_thread = -1;
static volatile bool s_audio_running = false;
static volatile bool s_stream_paused = true;
static int s_psp_chan = -1;

int is_playing = 0;

static void lock_audio(void) {
    if (s_audio_lock >= 0) {
        sceKernelWaitSema(s_audio_lock, 1, NULL);
    }
}

static void unlock_audio(void) {
    if (s_audio_lock >= 0) {
        sceKernelSignalSema(s_audio_lock, 1);
    }
}

Uint32 SDL_GetTicks(void) {
    return (Uint32)(sceKernelGetSystemTimeWide() / 1000ULL);
}

void SDL_Delay(Uint32 ms) {
    if (ms > 0) {
        sceKernelDelayThread((SceUInt)ms * 1000U);
    }
}

char *SDL_GetPrefPath(const char *org, const char *app) {
    (void)org;
    (void)app;
    char *p = (char *)malloc(3);
    if (p) {
        p[0] = '.';
        p[1] = '/';
        p[2] = '\0';
    }
    return p;
}

char *SDL_GetBasePath(void) {
    static char base[] = "./";
    return base;
}

int SDL_AtomicGet(SDL_atomic_t *a) {
    return a ? __atomic_load_n(&a->value, __ATOMIC_SEQ_CST) : 0;
}

int SDL_AtomicSet(SDL_atomic_t *a, int v) {
    return a ? __atomic_exchange_n(&a->value, v, __ATOMIC_SEQ_CST) : 0;
}

SDL_mutex *SDL_CreateMutex(void) {
    SDL_mutex *m = (SDL_mutex *)calloc(1, sizeof(SDL_mutex));
    if (!m) return NULL;
    m->sema = sceKernelCreateSema("sdl_mtx", 0, 1, 1, NULL);
    if (m->sema < 0) {
        free(m);
        return NULL;
    }
    return m;
}

void SDL_DestroyMutex(SDL_mutex *m) {
    if (!m) return;
    if (m->sema >= 0) sceKernelDeleteSema(m->sema);
    free(m);
}

int SDL_LockMutex(SDL_mutex *m) {
    if (!m || m->sema < 0) return -1;
    return sceKernelWaitSema(m->sema, 1, NULL) < 0 ? -1 : 0;
}

int SDL_UnlockMutex(SDL_mutex *m) {
    if (!m || m->sema < 0) return -1;
    return sceKernelSignalSema(m->sema, 1) < 0 ? -1 : 0;
}

static int psp_thread_entry(SceSize args, void *argp) {
    (void)args;
    SdlThreadTrampoline tramp = *(SdlThreadTrampoline *)argp;
    free(*(void **)argp); // unused if passed by struct value; keep argp copied below
    return tramp.fn(tramp.data);
}

static int psp_thread_wrapper(SceSize args, void *argp) {
    (void)args;
    SdlThreadTrampoline *t = *(SdlThreadTrampoline **)argp;
    SDL_ThreadFunction fn = t->fn;
    void *data = t->data;
    free(t);
    int rc = fn ? fn(data) : 0;
    sceKernelExitDeleteThread(rc);
    return rc;
}

SDL_Thread *SDL_CreateThread(SDL_ThreadFunction fn, const char *name, void *data) {
    (void)psp_thread_entry;
    if (!fn) return NULL;
    SdlThreadTrampoline *t = (SdlThreadTrampoline *)malloc(sizeof(SdlThreadTrampoline));
    if (!t) return NULL;
    t->fn = fn;
    t->data = data;

    SDL_Thread *th = (SDL_Thread *)calloc(1, sizeof(SDL_Thread));
    if (!th) {
        free(t);
        return NULL;
    }
    th->thid = sceKernelCreateThread(name ? name : "shock_thr", psp_thread_wrapper, 0x20,
                                     0x20000, PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU, NULL);
    if (th->thid < 0) {
        free(t);
        free(th);
        return NULL;
    }
    sceKernelStartThread(th->thid, sizeof(t), &t);
    return th;
}

void SDL_DetachThread(SDL_Thread *thread) {
    free(thread);
}

SDL_AudioStream *SDL_NewAudioStream(uint16_t src_format, Uint8 src_channels, int src_rate,
                                    uint16_t dst_format, Uint8 dst_channels, int dst_rate) {
    (void)dst_format;
    (void)dst_channels;
    (void)dst_rate;
    SDL_AudioStream *as = (SDL_AudioStream *)calloc(1, sizeof(SDL_AudioStream));
    if (!as) return NULL;
    as->src_format = src_format;
    as->src_channels = src_channels > 0 ? src_channels : 1;
    as->src_rate = src_rate > 0 ? src_rate : 22050;
    as->cap = AUDIO_RING_BYTES;
    as->ring = (uint8_t *)malloc(as->cap);
    as->sema = sceKernelCreateSema("sdl_as", 0, 1, 1, NULL);
    if (!as->ring || as->sema < 0) {
        if (as->sema >= 0) sceKernelDeleteSema(as->sema);
        free(as->ring);
        free(as);
        return NULL;
    }
    return as;
}

void SDL_FreeAudioStream(SDL_AudioStream *as) {
    if (!as) return;
    if (as->sema >= 0) sceKernelDeleteSema(as->sema);
    free(as->ring);
    free(as);
}

int SDL_AudioStreamPut(SDL_AudioStream *as, const void *buf, int len) {
    if (!as || !buf || len <= 0) return 0;
    sceKernelWaitSema(as->sema, 1, NULL);
    const uint8_t *src = (const uint8_t *)buf;
    size_t n = (size_t)len;
    if (n > as->cap - as->count) {
        n = as->cap - as->count;
    }
    for (size_t i = 0; i < n; i++) {
        as->ring[as->wr] = src[i];
        as->wr = (as->wr + 1) % as->cap;
    }
    as->count += n;
    sceKernelSignalSema(as->sema, 1);
    return 0;
}

int SDL_AudioStreamAvailable(SDL_AudioStream *as) {
    if (!as) return 0;
    sceKernelWaitSema(as->sema, 1, NULL);
    // Estimate converted stereo S16 48kHz bytes available
    size_t bytes_per_src_frame = (as->src_format == AUDIO_U8 ? 1u : 2u) * (size_t)as->src_channels;
    size_t src_frames = as->count / bytes_per_src_frame;
    size_t dst_frames = (src_frames * (size_t)PSP_MIX_RATE) / (size_t)as->src_rate;
    sceKernelSignalSema(as->sema, 1);
    return (int)(dst_frames * 4u);
}

int SDL_AudioStreamGet(SDL_AudioStream *as, void *buf, int len) {
    if (!as || !buf || len <= 0) return 0;
    sceKernelWaitSema(as->sema, 1, NULL);
    int16_t *out = (int16_t *)buf;
    int req_frames = len / 4;
    size_t bytes_per_src_frame = (as->src_format == AUDIO_U8 ? 1u : 2u) * (size_t)as->src_channels;
    double step = (double)as->src_rate / (double)PSP_MIX_RATE;
    int produced = 0;

    while (produced < req_frames && as->count >= bytes_per_src_frame) {
        uint8_t raw0 = as->ring[as->rd];
        int16_t s = 0;
        if (as->src_format == AUDIO_U8) {
            s = (int16_t)(((int)raw0 - 128) << 8);
        } else {
            uint8_t raw1 = as->ring[(as->rd + 1) % as->cap];
            s = (int16_t)((uint16_t)raw0 | ((uint16_t)raw1 << 8));
        }
        out[produced * 2 + 0] = s;
        out[produced * 2 + 1] = s;
        produced++;

        as->src_phase += step;
        while (as->src_phase >= 1.0 && as->count >= bytes_per_src_frame) {
            as->rd = (as->rd + bytes_per_src_frame) % as->cap;
            as->count -= bytes_per_src_frame;
            as->src_phase -= 1.0;
        }
    }
    sceKernelSignalSema(as->sema, 1);
    return produced * 4;
}

void SDL_AudioStreamClear(SDL_AudioStream *as) {
    if (!as) return;
    sceKernelWaitSema(as->sema, 1, NULL);
    as->rd = 0;
    as->wr = 0;
    as->count = 0;
    as->src_phase = 0.0;
    sceKernelSignalSema(as->sema, 1);
}

void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on) {
    (void)dev;
    s_stream_paused = (pause_on != 0);
}

int SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *message,
                             SDL_Window *window) {
    (void)flags;
    (void)window;
    printf("[MSG] %s: %s\n", title ? title : "", message ? message : "");
    return 0;
}

static bool parse_voc(const uint8_t *src, size_t len, uint8_t **out_pcm, size_t *out_len,
                      uint32_t *out_rate) {
    if (!src || len < 26) return false;
    if (memcmp(src, "Creative Voice File", 19) != 0) {
        // Fallback: raw 8-bit 11025 Hz mono PCM
        uint8_t *cpy = (uint8_t *)malloc(len);
        if (!cpy) return false;
        memcpy(cpy, src, len);
        *out_pcm = cpy;
        *out_len = len;
        *out_rate = 11025u;
        return true;
    }

    uint16_t data_off = (uint16_t)src[20] | ((uint16_t)src[21] << 8);
    if (data_off >= len) return false;

    size_t pos = data_off;
    uint32_t rate = 11025u;
    uint8_t *pcm = NULL;
    size_t pcm_len = 0;

    while (pos < len) {
        uint8_t btype = src[pos++];
        if (btype == 0) break;
        if (pos + 3 > len) break;
        uint32_t blen = (uint32_t)src[pos] | ((uint32_t)src[pos + 1] << 8) | ((uint32_t)src[pos + 2] << 16);
        pos += 3;
        if (pos + blen > len) break;

        if (btype == 1 && blen > 2) {
            uint8_t sr = src[pos];
            uint8_t codec = src[pos + 1];
            if (codec == 0) {
                rate = (sr < 256) ? (1000000u / (uint32_t)(256u - sr)) : 11025u;
                size_t dlen = blen - 2;
                uint8_t *npcm = (uint8_t *)realloc(pcm, pcm_len + dlen);
                if (npcm) {
                    pcm = npcm;
                    memcpy(pcm + pcm_len, src + pos + 2, dlen);
                    pcm_len += dlen;
                }
            }
        } else if (btype == 9 && blen > 12) {
            uint32_t srate = (uint32_t)src[pos] | ((uint32_t)src[pos + 1] << 8) |
                             ((uint32_t)src[pos + 2] << 16) | ((uint32_t)src[pos + 3] << 24);
            uint8_t bits = src[pos + 4];
            if (srate > 0 && bits == 8) {
                rate = srate;
                size_t dlen = blen - 12;
                uint8_t *npcm = (uint8_t *)realloc(pcm, pcm_len + dlen);
                if (npcm) {
                    pcm = npcm;
                    memcpy(pcm + pcm_len, src + pos + 12, dlen);
                    pcm_len += dlen;
                }
            }
        }
        pos += blen;
    }

    if (!pcm || pcm_len == 0) {
        free(pcm);
        return false;
    }
    *out_pcm = pcm;
    *out_len = pcm_len;
    *out_rate = rate;
    return true;
}

static int psp_audio_mixer_thread(SceSize args, void *argp) {
    (void)args;
    (void)argp;

    static int16_t out_buf[PSP_MIX_SAMPLES * 2];
    static int32_t mix_acc[PSP_MIX_SAMPLES * 2];
    static int16_t tmp_mus[PSP_MIX_SAMPLES * 2];
    static int16_t tmp_stm[PSP_MIX_SAMPLES * 2];

    while (s_audio_running) {
        memset(mix_acc, 0, sizeof(mix_acc));

        lock_audio();
        if (MusicDev != NULL) {
            memset(tmp_mus, 0, sizeof(tmp_mus));
            MusicCallback(&MusicDev, (Uint8 *)tmp_mus, sizeof(tmp_mus));
            for (int i = 0; i < PSP_MIX_SAMPLES * 2; i++) {
                mix_acc[i] += tmp_mus[i];
            }
        }

        if (!s_stream_paused && cutscene_audiostream != NULL) {
            memset(tmp_stm, 0, sizeof(tmp_stm));
            AudioStreamCallback(&cutscene_audiostream, (unsigned char *)tmp_stm, sizeof(tmp_stm));
            for (int i = 0; i < PSP_MIX_SAMPLES * 2; i++) {
                mix_acc[i] += tmp_stm[i];
            }
        }

        for (int v = 0; v < SND_MAX_SAMPLES; v++) {
            VocVoice *vc = &s_voices[v];
            if (!vc->active || !vc->pcm_u8 || vc->len == 0) continue;

            double step = (double)vc->src_rate / (double)PSP_MIX_RATE;
            int32_t vol = (vc->parms.vol > 255) ? 255 : vc->parms.vol;
            int32_t pan = (vc->parms.pan == 0) ? 64 : vc->parms.pan;
            int32_t rgain = (pan > 127) ? 127 : pan;
            int32_t lgain = 128 - rgain;

            for (int i = 0; i < PSP_MIX_SAMPLES; i++) {
                size_t idx = (size_t)vc->pos;
                if (idx >= vc->len) {
                    if (vc->loops_remaining == -1) {
                        vc->pos = 0.0;
                        idx = 0;
                    } else if (vc->loops_remaining > 1) {
                        vc->loops_remaining--;
                        vc->pos = 0.0;
                        idx = 0;
                    } else {
                        vc->active = false;
                        break;
                    }
                }
                int32_t s = ((int32_t)vc->pcm_u8[idx] - 128) << 8;
                mix_acc[i * 2 + 0] += (s * vol * lgain) >> 14;
                mix_acc[i * 2 + 1] += (s * vol * rgain) >> 14;
                vc->pos += step;
            }
        }
        unlock_audio();

        for (int i = 0; i < PSP_MIX_SAMPLES * 2; i++) {
            int32_t s = mix_acc[i];
            if (s > 32767) s = 32767;
            if (s < -32768) s = -32768;
            out_buf[i] = (int16_t)s;
        }
        sceAudioOutputBlocking(s_psp_chan, PSP_AUDIO_VOLUME_MAX, out_buf);
    }

    sceKernelExitDeleteThread(0);
    return 0;
}

int snd_start_digital(void) {
    if (s_audio_lock < 0) {
        s_audio_lock = sceKernelCreateSema("snd_lck", 0, 1, 1, NULL);
    }
    if (s_psp_chan < 0) {
        s_psp_chan = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, PSP_MIX_SAMPLES, PSP_AUDIO_FORMAT_STEREO);
    }
    InitReadXMI();

    if (s_psp_chan >= 0 && !s_audio_running) {
        s_audio_running = true;
        s_audio_thread = sceKernelCreateThread("psp_aud", psp_audio_mixer_thread, 0x22,
                                               0x20000, PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU, NULL);
        if (s_audio_thread >= 0) {
            sceKernelStartThread(s_audio_thread, 0, NULL);
        } else {
            s_audio_running = false;
        }
    }
    return OK;
}

int snd_sample_play(int snd_ref, int len, uchar *smp, struct snd_digi_parms *dprm) {
    (void)snd_ref;
    if (!smp || len <= 0 || !dprm) return ERR_NOEFFECT;

    uint8_t *pcm = NULL;
    size_t pcm_len = 0;
    uint32_t rate = 11025u;
    if (!parse_voc(smp, (size_t)len, &pcm, &pcm_len, &rate)) {
        return ERR_NOEFFECT;
    }

    lock_audio();
    int slot = -1;
    for (int i = 0; i < SND_MAX_SAMPLES; i++) {
        if (!s_voices[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        free(pcm);
        unlock_audio();
        return ERR_NOEFFECT;
    }

    free(s_voices[slot].pcm_u8);
    s_voices[slot].pcm_u8 = pcm;
    s_voices[slot].len = pcm_len;
    s_voices[slot].src_rate = rate;
    s_voices[slot].pos = 0.0;
    s_voices[slot].loops_remaining = (dprm->loops > 0) ? dprm->loops : -1;
    s_voices[slot].parms = *dprm;
    s_voices[slot].active = true;
    digi_parms_by_channel[slot] = *dprm;
    unlock_audio();
    return slot;
}

void snd_end_sample(int hnd_id) {
    if (hnd_id < 0 || hnd_id >= SND_MAX_SAMPLES) return;
    lock_audio();
    s_voices[hnd_id].active = false;
    free(s_voices[hnd_id].pcm_u8);
    s_voices[hnd_id].pcm_u8 = NULL;
    s_voices[hnd_id].len = 0;
    unlock_audio();
}

bool snd_sample_playing(int hnd_id) {
    if (hnd_id < 0 || hnd_id >= SND_MAX_SAMPLES) return false;
    return s_voices[hnd_id].active;
}

snd_digi_parms *snd_sample_parms(int hnd_id) {
    if (hnd_id < 0 || hnd_id >= SND_MAX_SAMPLES) return &digi_parms_by_channel[0];
    return &digi_parms_by_channel[hnd_id];
}

void snd_kill_all_samples(void) {
    for (int i = 0; i < SND_MAX_SAMPLES; i++) {
        snd_end_sample(i);
    }
    if (cutscene_audiostream != NULL) {
        SDL_AudioStreamClear(cutscene_audiostream);
    }
}

void snd_sample_reload_parms(snd_digi_parms *sdp) {
    if (!sdp || sdp < digi_parms_by_channel || sdp >= digi_parms_by_channel + SND_MAX_SAMPLES) {
        return;
    }
    int ch = (int)(sdp - digi_parms_by_channel);
    lock_audio();
    if (s_voices[ch].active) {
        s_voices[ch].parms = *sdp;
    }
    unlock_audio();
}

int MacTuneLoadTheme(char *theme_base, int themeID) {
    char filename[64];
    extern uchar track_table[8][4];
    extern uchar transition_table[9];
    extern uchar layering_table[32][10];
    extern uchar key_table[22][2];

    StopTheMusic();
    lock_audio();
    FreeXMI();
    if (!MusicDev) {
        unlock_audio();
        return OK;
    }

    if (strncmp(theme_base, "thm", 3)) {
        sprintf(filename, "res/sound/%s/%s.xmi", MusicDev->musicType, theme_base);
        ReadXMI(filename);
    } else {
        sprintf(filename, "res/sound/%s/thm%i.xmi", MusicDev->musicType, themeID);
        ReadXMI(filename);
        sprintf(filename, "res/sound/thm%i.bin", themeID);
        FILE *f = fopen_caseless(filename, "rb");
        if (f) {
            fread(track_table, 8 * 4, 1, f);
            fread(transition_table, 9, 1, f);
            fread(layering_table, 32 * 10, 1, f);
            fread(key_table, 22 * 2, 1, f);
            fclose(f);
        }
    }
    unlock_audio();
    return OK;
}

void MacTuneKillCurrentTheme(void) { StopTheMusic(); }
void snd_startup(void) {}
int snd_stop_digital(void) { return 1; }
