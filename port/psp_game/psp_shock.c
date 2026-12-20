#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <math.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "InitMac.h"
#include "Modding.h"
#include "Prefs.h"
#include "Shock.h"
#include "ShockBitmap.h"
#include "amaploop.h"
#include "gr2ss.h"
#include "hkeyfunc.h"
#include "mainloop.h"
#include "setup.h"
#include "shockolate_version.h"
#include "status.h"
#include "version.h"

#include "profile.h"
#include "port/frame.h"
#include "port/platform.h"
#include "port/psp/ge.h"

PSP_MODULE_INFO("Shockolate", 0, 0, 78);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_MAIN_THREAD_STACK_SIZE_KB(512);
PSP_HEAP_SIZE_KB(-2048);

static char pending[8192];
static size_t used;
static unsigned sequence, dropped;

void psp_boot_trace(const char *step) {
    int saved = errno;
    char line[256];
    int size = snprintf(line, sizeof line, "%u lost=%u %.200s\n", ++sequence, dropped, step);
    if (size > 0 && (size_t)size <= sizeof pending - used) {
        memcpy(pending + used, line, size);
        used += size;
    } else {
        ++dropped;
    }
    SceUID fd = sceIoOpen("psp_boot.log", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (fd >= 0) {
        size_t sent = 0;
        while (sent < used) {
            int n = sceIoWrite(fd, pending + sent, used - sent);
            if (n <= 0)
                break;
            sent += n;
        }
        if (sceIoClose(fd) < 0)
            ++dropped;
        used -= sent;
        memmove(pending, pending + sent, used);
    }
    errno = saved;
}

void __assert_func(const char *file, int line, const char *func, const char *expr) {
    char msg[256];
    snprintf(msg, sizeof(msg), "ASSERT: %s:%d (%s): %s",
             file ? file : "?", line, func ? func : "?", expr ? expr : "?");
    psp_boot_trace(msg);
    sceKernelExitGame();
    for (;;) {
        sceKernelDelayThread(100000);
    }
}

#define boot_trace psp_boot_trace

bool gPlayingGame = false;
grs_screen *cit_screen = NULL;
SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_AudioDeviceID device = 1;
int num_args = 0;
char **arg_values = NULL;
char gShockResDir[1024] = "";

extern grs_screen *svga_screen;
extern void init_all(void);
extern errtype load_da_palette(void);
extern void CreateDefaultKeybindsFile(void);
extern void LoadHotkeyKeybinds(void);
extern void LoadMoveKeybinds(void);

bool UseCutscenePalette = false;

int ftruncate(int fd, off_t length) {
    (void)fd;
    (void)length;
    return 0;
}

static PortPlatform g_psp_plat;
static bool g_psp_ge_ready = false;
static PortPalette256 g_psp_pal;
static SDL_Window s_win_stub = {320, 200};
static SDL_Renderer s_ren_stub = {320, 200};

static int psp_dummy_init(void *ctx) {
    (void)ctx;
    return 0;
}

static void psp_dummy_shutdown(void *ctx) {
    (void)ctx;
}

void psp_load_failure(const char *reason) {
    boot_trace(reason);
    if (g_psp_ge_ready)
        port_present_shutdown();
    pspDebugScreenInit();
    pspDebugScreenPrintf("Load failed: %s\nSee psp_boot.log. Returning to menu.", reason);
    for (int i = 0; i < 300 && !port_platform_should_exit(&g_psp_plat); ++i) {
        port_platform_poll_callbacks(&g_psp_plat);
        sceDisplayWaitVblankStart();
    }
    port_platform_stop(&g_psp_plat);
    sceKernelExitGame();
    for (;;) sceKernelDelayThread(100000);
}

void InitSDL(void) {
    gr_init();

    gr_set_mode(GRM_320x200x8, TRUE);

    SetupOffscreenBitmaps(grd_cap->w, grd_cap->h);
    window = &s_win_stub;
    renderer = &s_ren_stub;
    window->w = grd_cap->w;
    window->h = grd_cap->h;
    renderer->w = grd_cap->w;
    renderer->h = grd_cap->h;

    svga_screen = cit_screen = gr_alloc_screen(grd_cap->w, grd_cap->h);
    gr_set_screen(svga_screen);
    gr_alloc_ipal();

    if (!g_psp_ge_ready) {
        if (port_present_init(true) == PORT_FRAME_OK) {
            g_psp_ge_ready = true;
        }
    }
    SDLDraw();
}

void SetSDLPalette(int index, int count, uchar *pal) {
    static bool gammalut_init = false;
    static uchar gammalut[100 - 10 + 1][256];
    if (!gammalut_init) {
        double factor = 2.2;
        for (int i = 10; i <= 100; i++) {
            double gamma = (double)i / 100.0;
            gamma = 1.0 - gamma;
            gamma *= gamma;
            gamma = 1.0 - gamma;
            gamma = 1.0 / (gamma * factor);
            for (int j = 0; j < 256; j++) {
                gammalut[i - 10][j] = (uchar)(pow((double)j / 255.0, gamma) * 255.0);
            }
        }
        gammalut_init = true;
    }

    int gam = gShockPrefs.doGamma;
    if (gam < 10) gam = 10;
    if (gam > 100) gam = 100;
    gam -= 10;

    if (pal == NULL || count <= 0 || index < 0 || index + count > 256) {
        return;
    }

    uint8_t adj[256 * 3];
    for (int i = 0; i < count; i++) {
        adj[i * 3 + 0] = gammalut[gam][pal[i * 3 + 0]];
        adj[i * 3 + 1] = gammalut[gam][pal[i * 3 + 1]];
        adj[i * 3 + 2] = gammalut[gam][pal[i * 3 + 2]];
    }
    port_palette_set_rgb(&g_psp_pal, index, count, adj, UseCutscenePalette);
}

void SDLDraw(void) {
    port_platform_poll_callbacks(&g_psp_plat);
    if (port_platform_should_exit(&g_psp_plat)) {
        gPlayingGame = false;
    }
    if (g_psp_plat.suspended || !g_psp_ge_ready || drawSurface == NULL || drawSurface->pixels == NULL) {
        return;
    }

    PortIndexedFrame frame;
    frame.pixels = (const uint8_t *)drawSurface->pixels;
    frame.width = drawSurface->w;
    frame.height = drawSurface->h;
    frame.pitch = drawSurface->pitch;
    extern uchar game_paused;
    static bool presented;
    bool playing = _current_loop == GAME_LOOP || _current_loop == FULLSCREEN_LOOP;
    if (!playing)
        presented = false;
    if (playing && !presented)
        boot_trace("game: presenting");
    int result = port_present_frame(&frame, &g_psp_pal, false, NULL);
    if (result == PORT_FRAME_OK)
        profile_frame(playing && !game_paused);
    if (playing && !presented && result == PORT_FRAME_OK) {
        char display[80];
        snprintf(display, sizeof display, "display: %dx%d -> %dx%d", frame.width, frame.height,
                 PORT_GE_SCREEN_W, PORT_GE_SCREEN_H);
        boot_trace(display);
        presented = true;
        boot_trace("game: presented");
    }
}

void CaptureMouse(bool capture) {
    (void)capture;
}

bool CheckArgument(char *arg) {
    if (!arg) return false;
    for (int i = 1; i < num_args; i++) {
        if (strcmp(arg_values[i], arg) == 0) {
            return true;
        }
    }
    return false;
}

int main(int argc, char **argv) {
    num_args = argc;
    arg_values = argv;

    sceIoRemove("psp_boot.log");
    boot_trace("boot: start");

    PortStageOps stages[1] = {
        {"shock_game", psp_dummy_init, NULL, NULL, psp_dummy_shutdown, NULL},
    };
    memset(&g_psp_plat, 0, sizeof(g_psp_plat));
    PortPlatformConfig pcfg = {
        stages, 1, port_platform_default_clock_ms, NULL, PORT_DEFAULT_MAX_DELTA_MS, true,
    };
    (void)port_platform_start(&g_psp_plat, &pcfg);
    boot_trace("boot: platform_start");

    log_set_quiet(0);
    log_set_level(LOG_INFO);

    // Check res/data/archive.dat exists before entering init_all()
    extern FILE *fopen_caseless(const char *path, const char *mode);
    FILE *probe = fopen_caseless("res/data/archive.dat", "rb");
    if (!probe) {
        boot_trace("boot: missing archive.dat");
        pspDebugScreenInit();
        pspDebugScreenPrintf("Shockolate PSP (%s)\n", SHOCKOLATE_VERSION);
        pspDebugScreenPrintf("Missing res/data/archive.dat - copy System Shock DATA/* to PSP/GAME/SHOCKOLATE/res/data/\n");
        for (int i = 0; i < 300 && !port_platform_should_exit(&g_psp_plat); i++) {
            port_platform_poll_callbacks(&g_psp_plat);
            sceDisplayWaitVblankStart();
        }
        port_platform_stop(&g_psp_plat);
        sceKernelExitGame();
        return 1;
    }
    fclose(probe);

    InitMac();
    SetDefaultPrefs();
    LoadPrefs();
    // Skip intro splash/cutscene on boot; go straight to the Main Menu (Journey screen)
    gShockPrefs.prefPlayIntro = 0;
    // Ensure OpenGL stays disabled
    gShockPrefs.doUseOpenGL = false;

    CreateDefaultKeybindsFile();
    LoadHotkeyKeybinds();
    LoadMoveKeybinds();

    ProcessModArgs(argc, argv);

    boot_trace("boot: before init_all");
    init_all();
    boot_trace("boot: after init_all");
    setup_init();
    boot_trace("boot: after setup_init");

    gPlayingGame = true;

    load_da_palette();
    gr_clear(0xFF);
    boot_trace("boot: before splash_draw");

    splash_draw(false);
    boot_trace("boot: after splash_draw");

    _new_mode = _current_loop = SETUP_LOOP;
    loopmode_enter(SETUP_LOOP);
    boot_trace("boot: after SETUP_LOOP enter");

#ifdef PSP_TEST_NEW_GAME
    extern errtype journey_newgame_func(void);
    extern errtype journey_difficulty_func(uchar);
    extern uchar mainloop_step(void);
    boot_trace("test: New Game");
    journey_difficulty_func(TRUE);
    journey_newgame_func();
    for (int i = 0; i < 45 && mainloop_step(); ++i) {
        if (i == 15)
            change_mode_func(0, 0, FULLSCREEN_LOOP);
        if (i == 30)
            change_mode_func(0, 0, GAME_LOOP);
    }
    boot_trace("test: loop complete");
#else
    mainloop(argc, argv);
#endif

    profile_frame(false);
    boot_trace("boot: shutdown");
    status_bio_end();
    stop_music();

    if (g_psp_ge_ready) {
        port_present_shutdown();
        g_psp_ge_ready = false;
    }
    port_platform_stop(&g_psp_plat);
    sceKernelExitGame();
    return 0;
}
