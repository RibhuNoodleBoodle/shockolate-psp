#ifndef SHOCKOLATE_PSP_GAME_SDL_SHIM_H
#define SHOCKOLATE_PSP_GAME_SDL_SHIM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t Uint8;
typedef int8_t Sint8;
typedef uint16_t Uint16;
typedef int16_t Sint16;
typedef uint32_t Uint32;
typedef int32_t Sint32;
typedef uint64_t Uint64;
typedef int64_t Sint64;

typedef enum {
    SDL_FALSE = 0,
    SDL_TRUE = 1
} SDL_bool;

#define AUDIO_U8 0x0008u
#define AUDIO_S16LSB 0x8010u
#define AUDIO_S16SYS AUDIO_S16LSB

#define SDL_BUTTON(X) (1u << ((X) - 1))
#define SDL_BUTTON_LEFT 1
#define SDL_BUTTON_MIDDLE 2
#define SDL_BUTTON_RIGHT 3
#define SDL_BUTTON_LMASK SDL_BUTTON(SDL_BUTTON_LEFT)
#define SDL_BUTTON_RMASK SDL_BUTTON(SDL_BUTTON_RIGHT)

#define SDL_QUERY -1
#define SDL_DISABLE 0
#define SDL_ENABLE 1

#define KMOD_NONE 0x0000
#define KMOD_SHIFT 0x0003
#define KMOD_ALT 0x0300

typedef int32_t SDL_Keycode;
typedef uint16_t SDL_Keymod;
typedef uint32_t SDL_AudioDeviceID;

typedef struct SDL_Color {
    Uint8 r;
    Uint8 g;
    Uint8 b;
    Uint8 a;
} SDL_Color;

typedef struct SDL_Palette {
    int ncolors;
    SDL_Color *colors;
} SDL_Palette;

typedef struct SDL_Surface {
    Uint32 flags;
    void *format;
    int w;
    int h;
    int pitch;
    void *pixels;
} SDL_Surface;

typedef struct SDL_Window {
    int w;
    int h;
} SDL_Window;

typedef struct SDL_Renderer {
    int w;
    int h;
} SDL_Renderer;

typedef void (*SDL_AudioCallback)(void *userdata, Uint8 *stream, int len);

typedef struct SDL_AudioSpec {
    int freq;
    uint16_t format;
    Uint8 channels;
    Uint8 silence;
    Uint16 samples;
    Uint16 padding;
    Uint32 size;
    SDL_AudioCallback callback;
    void *userdata;
} SDL_AudioSpec;

typedef struct SDL_AudioStream SDL_AudioStream;
typedef struct SDL_mutex SDL_mutex;
typedef struct SDL_Thread SDL_Thread;

typedef struct SDL_atomic_t {
    int value;
} SDL_atomic_t;

typedef int (*SDL_ThreadFunction)(void *data);

#define SDL_memset memset
#define SDL_memcpy memcpy
#define SDL_free free

Uint32 SDL_GetTicks(void);
void SDL_Delay(Uint32 ms);

char *SDL_GetPrefPath(const char *org, const char *app);
char *SDL_GetBasePath(void);

int SDL_AtomicGet(SDL_atomic_t *a);
int SDL_AtomicSet(SDL_atomic_t *a, int v);

SDL_mutex *SDL_CreateMutex(void);
void SDL_DestroyMutex(SDL_mutex *mutex);
int SDL_LockMutex(SDL_mutex *mutex);
int SDL_UnlockMutex(SDL_mutex *mutex);

SDL_Thread *SDL_CreateThread(SDL_ThreadFunction fn, const char *name, void *data);
void SDL_DetachThread(SDL_Thread *thread);

SDL_AudioStream *SDL_NewAudioStream(uint16_t src_format, Uint8 src_channels, int src_rate,
                                    uint16_t dst_format, Uint8 dst_channels, int dst_rate);
void SDL_FreeAudioStream(SDL_AudioStream *stream);
int SDL_AudioStreamPut(SDL_AudioStream *stream, const void *buf, int len);
int SDL_AudioStreamGet(SDL_AudioStream *stream, void *buf, int len);
int SDL_AudioStreamAvailable(SDL_AudioStream *stream);
void SDL_AudioStreamClear(SDL_AudioStream *stream);
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on);

Uint32 SDL_GetMouseState(int *x, int *y);
Uint32 SDL_GetRelativeMouseState(int *x, int *y);
int SDL_SetRelativeMouseMode(SDL_bool enabled);
int SDL_ShowCursor(int toggle);
void SDL_GetWindowSize(SDL_Window *window, int *w, int *h);
void SDL_WarpMouseInWindow(SDL_Window *window, int x, int y);
int SDL_RenderGetLogicalSize(SDL_Renderer *renderer, int *w, int *h);
SDL_Keymod SDL_GetModState(void);
int SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *message,
                             SDL_Window *window);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PSP_GAME_SDL_SHIM_H
