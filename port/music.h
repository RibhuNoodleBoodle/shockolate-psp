#ifndef SHOCKOLATE_PORT_MUSIC_H
#define SHOCKOLATE_PORT_MUSIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "port/audio.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_MUSIC_BLOCK_FRAMES PORT_AUDIO_FRAME_SAMPLES // 1024 frames = 21.33 ms @ 48 kHz
#define PORT_MUSIC_BUDGET_US 21333u
#define PORT_MUSIC_MAX_EVENTS 64u

#define PORT_MUSIC_OK 0
#define PORT_MUSIC_ERR_INVALID -1
#define PORT_MUSIC_ERR_STATE -2
#define PORT_MUSIC_ERR_BAD_BANK -3
#define PORT_MUSIC_ERR_FULL -4

typedef enum PortMusicEmu {
    PORT_MUSIC_EMU_DOSBOX = 0,
    PORT_MUSIC_EMU_NUKED_174 = 1
} PortMusicEmu;

typedef enum PortMusicEventType {
    PORT_MUSIC_EV_PROGRAM = 0,
    PORT_MUSIC_EV_NOTE_ON = 1,
    PORT_MUSIC_EV_NOTE_OFF = 2,
    PORT_MUSIC_EV_CC = 3
} PortMusicEventType;

typedef struct PortMusicEvent {
    uint32_t time_ms;
    PortMusicEventType type;
    uint8_t ch;
    uint8_t p1;
    uint8_t p2;
} PortMusicEvent;

typedef struct PortMusicSys {
    bool initialized;
    bool playing;
    bool worker_started;
    bool worker_joined;
    bool stop_requested;
    bool mutex_ready;

    PortAudioSystem *audio;
    void *adl_player; // struct ADL_MIDIPlayer *
    int current_bank;
    int current_theme_id;
    PortMusicEmu emu_mode;

    PortMusicEvent events[PORT_MUSIC_MAX_EVENTS];
    size_t event_count;
    size_t next_event;
    uint32_t block_idx;
    uint64_t samples_generated;

    uint32_t max_note_drift_ms;
    uint32_t notes_on;
    uint32_t notes_off;
    uint32_t theme_switches;
    uint32_t bad_bank_rejects;
    uint32_t cpu_overload_downshifts;
    uint32_t dosbox_block_us;
    uint32_t nuked_block_us;
    uint32_t pcm_crc32;
    uint32_t worker_heartbeats;
} PortMusicSys;

int port_music_init(PortMusicSys *sys, PortAudioSystem *audio, PortMusicEmu emu);
void port_music_shutdown(PortMusicSys *sys);

int port_music_set_bank(PortMusicSys *sys, int bank_id);
int port_music_start_theme(PortMusicSys *sys, int theme_id, const PortMusicEvent *events,
                           size_t event_count);
int port_music_step_block(PortMusicSys *sys, uint32_t *out_block_us);
bool port_music_check_cpu_budget(PortMusicSys *sys, uint32_t measured_block_us,
                                 uint32_t budget_us);

int port_music_run_self_test(const char *read_root, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_MUSIC_H
