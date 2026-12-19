# Shockolate PSP — SDL2 Compatibility & Service Decisions (M04)

## Measured SDK & Runtime Environment

- **SDL2 Package (`psp-pkg-config sdl2`)**: `2.32.10` (`SDL_VERSION` compiled `2.32.10`, `SDL_GetVersion` linked `2.32.10`; no SDL3 linkage).
- **SDL2_mixer Package (`psp-pkg-config SDL2_mixer`)**: `2.8.2` (header/library present in `.port/sdk/psp`).
- **Compiled `SDL_config.h` Drivers**:
  - Video: `SDL_VIDEO_DRIVER_PSP=1`, `SDL_VIDEO_DRIVER_OFFSCREEN=1`, `SDL_VIDEO_DRIVER_DUMMY=1`, `SDL_VIDEO_RENDER_PSP=1`, `SDL_VIDEO_OPENGL=1`
  - Audio: `SDL_AUDIO_DRIVER_PSP=1`, `SDL_AUDIO_DRIVER_DISK=1`, `SDL_AUDIO_DRIVER_DUMMY=1`
  - Input/System: `SDL_JOYSTICK_PSP=1`, `SDL_JOYSTICK_VIRTUAL=1`, `SDL_THREAD_PSP=1`, `SDL_TIMER_PSP=1`, `SDL_POWER_PSP=1`, `SDL_FILESYSTEM_PSP=1`, `SDL_LOADSO_DISABLED=1`
- **Target Emulator Run (`PPSSPPHeadless v2.0.1`)**:
  - Non-video `EBOOT.PBP`: `SDL_NONVIDEO_PROBE: PASS (0)` and clean return to `pspDebugScreen` hello (`BUILD_ID: shockolate-psp-0.7.8-m04`).
  - Isolated video `vprobe/EBOOT.PBP`: `SDL_VIDEO_INIT: OK drv=PSP`, `SDL_WINDOW: OK w=480 h=272`, `SDL_RENDERER: OK name=PSP flags=0xa`, `SDL_VIDEO_UNWIND: was_init=0x0`.
  - Link-map check (`sdl_video_probe.map`): `libSDL2.a(SDL_render_psp.c.obj)` pulls `libpspgu.a(sceGuInit.o)` and `SDL_pspvideo.c.obj` calls `sceGuClearDepth`, confirming SDL video/renderer claims GU.

## Per-Service Measurements & Decisions

|Desktop dependency|Measured PSP SDL2 result (`2.32.10` in `PPSSPPHeadless v2.0.1`)|Production decision & owner|
|---|---|---|
|Video / Window / Renderer / GL (`Shock.c` `SDL_Init(SDL_INIT_VIDEO)`, `SDL_CreateWindow`, `SDL_CreateRenderer`, `OpenGL.cc`)|Drivers: `PSP offscreen dummy`. `SDL_InitSubSystem(SDL_INIT_VIDEO)` succeeds (`drv=PSP`), window `480x272`, renderer `PSP` (`flags=0xa`), but pulls `sceGuInit` / `sceGuClearDepth` and claims GU.|Disabled in production (`SDL_INIT_VIDEO` never initialized; `SDL_MAIN_HANDLED` keeps `main.c` ownership). Native `sceGu`/`sceGe` owns display (`port/psp/ge.c` in M09+).|
|8-bit Surface & Palette (`ShockBitmap.c`)|`SDL_CreateRGBSurfaceWithFormat(0, 320, 200, 8, SDL_PIXELFORMAT_INDEX8)` + `SDL_AllocPalette(256)` succeed without video init (`w=320 h=200 pitch=320 ncolors=256`).|Use direct indexed pixel + palette buffers (`port/frame.h` / `port/psp/present.c` in M10+) to avoid unnecessary surface indirection.|
|Input (`sdl_events.c` keyboard, relative mouse, joystick)|`SDL_INIT_JOYSTICK` succeeds: `count=1 name0=PSP builtin joypad`. No native keyboard/relative-mouse hardware on PSP.|Do not rely on desktop SDL relative mouse/keyboard emulation. Native `sceCtrlSetSamplingMode` / `sceCtrlPeekBufferPositive` owns input (`port/pad.h`, `port/psp/controller.c` in M07–08).|
|Timer & Threads (`TickCount`, `Xmi.c`)|`SDL_INIT_TIMER` OK (`t0=0 t1=5 dt=5` over `SDL_Delay(5)`). `SDL_CreateThread` + `SDL_CreateMutex` + `SDL_WaitThread` OK (`join_rc=42`).|Use native PSP `sceKernelGetSystemTimeWide` / `port/platform.h` clock in M05 for deterministic suspend-safe timing; kernel/SDL threads remain viable for audio worker.|
|Audio (`SDLSound.c`, `cutsloop.c`)|Drivers: `psp disk dummy`. `SDL_OpenAudioDevice` (`drv=psp`) succeeds at `freq=48000 ch=2 samples=1024`. Negative hint `"invalid_missing_driver"` fails cleanly (`rc=-1`, `SDL_GetError()` non-empty) and unwinds (`was_init=0x0`).|Keep `SDL_INIT_AUDIO` / `sceAudioChReserve` single-sink decision cleanly isolated until M21 after silent gameplay baseline (`port/audio.h`).|
|Paths & Saves (`Prefs.c`, `RES`)|`SDL_GetPrefPath` excluded by design; `SDL_FILESYSTEM_PSP=1` not required.|Use explicit relative root/private paths (`port/paths.h` / `port/psp/paths.c` in M06) and versioned storage adapter (`port/storage.h` in M25).|
