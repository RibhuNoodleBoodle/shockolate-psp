#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#ifdef __PSP__
#include <pspkernel.h>
#endif

static void dummy_audio_cb(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
    if (stream != NULL && len > 0) {
        memset(stream, 0, (size_t)len);
    }
}

static int probe_thread_fn(void *data) {
    SDL_mutex *mtx = (SDL_mutex *)data;
    if (mtx != NULL && SDL_LockMutex(mtx) == 0) {
        SDL_UnlockMutex(mtx);
        return 42;
    }
    return -1;
}

int shockolate_psp_sdl_probe_nonvideo(char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap == 0) {
        return -1;
    }
    size_t pos = 0;
    int rc = 0;

    SDL_version compiled;
    SDL_version linked;
    SDL_VERSION(&compiled);
    SDL_GetVersion(&linked);

    if (compiled.major != 2 || linked.major != 2) {
        snprintf(out_buf, out_cap, "SDL_PROBE_ERROR: unexpected major version %d/%d\n", compiled.major, linked.major);
        return -2;
    }

    int n = snprintf(out_buf + pos, out_cap - pos, "SDL_VER: compiled=%u.%u.%u linked=%u.%u.%u\n",
                     compiled.major, compiled.minor, compiled.patch, linked.major, linked.minor, linked.patch);
    if (n > 0 && (size_t)n < out_cap - pos) {
        pos += (size_t)n;
    }

    // Enumerate compiled audio drivers before init
    int num_adrv = SDL_GetNumAudioDrivers();
    n = snprintf(out_buf + pos, out_cap - pos, "SDL_AUDIO_DRIVERS(%d):", num_adrv);
    if (n > 0 && (size_t)n < out_cap - pos) {
        pos += (size_t)n;
    }
    for (int i = 0; i < num_adrv; i++) {
        const char *drv = SDL_GetAudioDriver(i);
        n = snprintf(out_buf + pos, out_cap - pos, " %s", drv ? drv : "?");
        if (n > 0 && (size_t)n < out_cap - pos) {
            pos += (size_t)n;
        }
    }
    n = snprintf(out_buf + pos, out_cap - pos, "\n");
    if (n > 0 && (size_t)n < out_cap - pos) {
        pos += (size_t)n;
    }

    // Track initialized subsystems for deterministic reverse-order unwind.
    Uint32 inited = 0;

    // 1. Timer
    if (SDL_InitSubSystem(SDL_INIT_TIMER) != 0) {
        n = snprintf(out_buf + pos, out_cap - pos, "SDL_TIMER: FAIL (%s)\n", SDL_GetError());
        rc = -3;
        goto unwind;
    }
    inited |= SDL_INIT_TIMER;
    {
        Uint32 t0 = SDL_GetTicks();
        SDL_Delay(5);
        Uint32 t1 = SDL_GetTicks();
        n = snprintf(out_buf + pos, out_cap - pos, "SDL_TIMER: OK t0=%u t1=%u dt=%u\n", (unsigned)t0, (unsigned)t1,
                     (unsigned)(t1 - t0));
        if (n > 0 && (size_t)n < out_cap - pos) {
            pos += (size_t)n;
        }
    }

    // 2. Joystick
    if (SDL_InitSubSystem(SDL_INIT_JOYSTICK) != 0) {
        n = snprintf(out_buf + pos, out_cap - pos, "SDL_JOYSTICK: FAIL (%s)\n", SDL_GetError());
        rc = -4;
        goto unwind;
    }
    inited |= SDL_INIT_JOYSTICK;
    {
        int njoy = SDL_NumJoysticks();
        const char *jname = (njoy > 0) ? SDL_JoystickNameForIndex(0) : "none";
        n = snprintf(out_buf + pos, out_cap - pos, "SDL_JOYSTICK: OK count=%d name0=%s\n", njoy,
                     jname ? jname : "null");
        if (n > 0 && (size_t)n < out_cap - pos) {
            pos += (size_t)n;
        }
    }

    // 3. Audio (driver + callback device open/close)
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        n = snprintf(out_buf + pos, out_cap - pos, "SDL_AUDIO: FAIL (%s)\n", SDL_GetError());
        rc = -5;
        goto unwind;
    }
    inited |= SDL_INIT_AUDIO;
    {
        const char *cur_adrv = SDL_GetCurrentAudioDriver();
        SDL_AudioSpec want, have;
        SDL_zero(want);
        SDL_zero(have);
        want.freq = 48000;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = 1024;
        want.callback = dummy_audio_cb;
        SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (dev == 0) {
            n = snprintf(out_buf + pos, out_cap - pos, "SDL_AUDIO: drv=%s open=FAIL (%s)\n",
                         cur_adrv ? cur_adrv : "none", SDL_GetError());
        } else {
            n = snprintf(out_buf + pos, out_cap - pos, "SDL_AUDIO: drv=%s open=OK freq=%d ch=%d samples=%d\n",
                         cur_adrv ? cur_adrv : "none", have.freq, (int)have.channels, (int)have.samples);
            SDL_CloseAudioDevice(dev);
        }
        if (n > 0 && (size_t)n < out_cap - pos) {
            pos += (size_t)n;
        }
    }

    // 4. Indexed 8-bit software surface & palette (no video init)
    {
        SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormat(0, 320, 200, 8, SDL_PIXELFORMAT_INDEX8);
        SDL_Palette *pal = SDL_AllocPalette(256);
        if (surf == NULL || pal == NULL) {
            n = snprintf(out_buf + pos, out_cap - pos, "SDL_SURFACE8: FAIL (%s)\n", SDL_GetError());
            if (pal) {
                SDL_FreePalette(pal);
            }
            if (surf) {
                SDL_FreeSurface(surf);
            }
            rc = -6;
            goto unwind;
        }
        n = snprintf(out_buf + pos, out_cap - pos, "SDL_SURFACE8: OK w=%d h=%d pitch=%d ncolors=%d\n", surf->w, surf->h,
                     surf->pitch, pal->ncolors);
        if (n > 0 && (size_t)n < out_cap - pos) {
            pos += (size_t)n;
        }
        SDL_FreePalette(pal);
        SDL_FreeSurface(surf);
    }

    // 5. Thread & mutex
    {
        SDL_mutex *mtx = SDL_CreateMutex();
        SDL_Thread *thr = (mtx != NULL) ? SDL_CreateThread(probe_thread_fn, "sdl_probe", mtx) : NULL;
        int thr_rc = 0;
        if (mtx == NULL || thr == NULL) {
            n = snprintf(out_buf + pos, out_cap - pos, "SDL_THREAD: FAIL (%s)\n", SDL_GetError());
            if (mtx) {
                SDL_DestroyMutex(mtx);
            }
            rc = -7;
            goto unwind;
        }
        SDL_WaitThread(thr, &thr_rc);
        SDL_DestroyMutex(mtx);
        n = snprintf(out_buf + pos, out_cap - pos, "SDL_THREAD: OK join_rc=%d\n", thr_rc);
        if (n > 0 && (size_t)n < out_cap - pos) {
            pos += (size_t)n;
        }
    }

    // 6. Negative test: invalid driver init failure unwinds cleanly
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    inited &= ~SDL_INIT_AUDIO;
    SDL_SetHint(SDL_HINT_AUDIODRIVER, "invalid_missing_driver");
    SDL_ClearError();
    int bad_rc = SDL_InitSubSystem(SDL_INIT_AUDIO);
    const char *bad_err = SDL_GetError();
    SDL_SetHint(SDL_HINT_AUDIODRIVER, "");
    if (bad_rc == 0) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        n = snprintf(out_buf + pos, out_cap - pos, "SDL_FAIL_UNWIND: FAIL (unexpected success)\n");
        rc = -8;
        goto unwind;
    }
    n = snprintf(out_buf + pos, out_cap - pos, "SDL_FAIL_UNWIND: OK rc=%d err=%s\n", bad_rc,
                 (bad_err && bad_err[0]) ? bad_err : "none");
    if (n > 0 && (size_t)n < out_cap - pos) {
        pos += (size_t)n;
    }

unwind:
    if (inited & SDL_INIT_AUDIO) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    if (inited & SDL_INIT_JOYSTICK) {
        SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
    }
    if (inited & SDL_INIT_TIMER) {
        SDL_QuitSubSystem(SDL_INIT_TIMER);
    }
    SDL_Quit();
    Uint32 left = SDL_WasInit(0);
    n = snprintf(out_buf + pos, out_cap - pos, "SDL_UNWIND_CLEAN: %s (was_init=0x%x)\n", left == 0 ? "OK" : "FAIL",
                 (unsigned)left);
    if (n > 0 && (size_t)n < out_cap - pos) {
        pos += (size_t)n;
    }
    return (rc == 0 && left == 0) ? 0 : (rc != 0 ? rc : -9);
}

#ifdef SHOCKOLATE_SDL_VIDEO_PROBE_MAIN
PSP_MODULE_INFO("shockolate_sdl_vprobe", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

int main(void) {
    SDL_SetMainReady();
    int num_vdrv = SDL_GetNumVideoDrivers();
    printf("SDL_VIDEO_DRIVERS(%d):", num_vdrv);
    for (int i = 0; i < num_vdrv; i++) {
        const char *drv = SDL_GetVideoDriver(i);
        printf(" %s", drv ? drv : "?");
    }
    printf("\n");

    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        printf("SDL_VIDEO_INIT: FAIL (%s)\n", SDL_GetError());
        SDL_Quit();
        sceKernelExitGame();
        return 1;
    }

    const char *cur_vdrv = SDL_GetCurrentVideoDriver();
    printf("SDL_VIDEO_INIT: OK drv=%s\n", cur_vdrv ? cur_vdrv : "none");

    SDL_Window *win = SDL_CreateWindow("vprobe", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 480, 272, 0);
    if (win == NULL) {
        printf("SDL_WINDOW: FAIL (%s)\n", SDL_GetError());
    } else {
        int w = 0, h = 0;
        SDL_GetWindowSize(win, &w, &h);
        printf("SDL_WINDOW: OK w=%d h=%d\n", w, h);
        SDL_Renderer *ren = SDL_CreateRenderer(win, -1, 0);
        if (ren == NULL) {
            printf("SDL_RENDERER: FAIL (%s)\n", SDL_GetError());
        } else {
            SDL_RendererInfo rinfo;
            SDL_zero(rinfo);
            SDL_GetRendererInfo(ren, &rinfo);
            printf("SDL_RENDERER: OK name=%s flags=0x%x\n", rinfo.name ? rinfo.name : "?", (unsigned)rinfo.flags);
            SDL_DestroyRenderer(ren);
        }
        SDL_DestroyWindow(win);
    }

    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    SDL_Quit();
    printf("SDL_VIDEO_UNWIND: was_init=0x%x\n", (unsigned)SDL_WasInit(0));
    fflush(stdout);
    sceKernelExitGame();
    return 0;
}
#endif
