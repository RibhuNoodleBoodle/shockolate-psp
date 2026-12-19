# Target contract

Reference letters resolve in REFERENCES.md. Verified declarations establish API names only. All runtime behavior below is a test proposal unless stated.

A/B establish a MIPS-derived processor, 32 MB baseline SDRAM (later 64 MB), 2 MB GE eDRAM, and 480×272 display. Target PSP-1000 first. Measure actual clocks, free heap and largest block at startup. Never spend the full physical total. Check fixed-width integer, pointer, signed shift and alignment behavior using psp-gcc and psp-g++ probes with map files. Test default clocks before any optional speed change.

B/C/D document PSPDEV, psp-cmake, SDK libraries and an SDL2 port. psp-gcc was absent from PATH. No target binary or installed package version verified. Select upstream SDL2 release-2.32.10 to match local CMake, subject to M04. Use an authorized local PSPDEV distribution under .port/sdk with recorded archive digest, PSPDEV pointing there and its bin first on PATH. Check psp-gcc -v, psp-g++ -v, psp-config --pspsdk-path and psp-pkg-config --modversion sdl2 against headers and link map. Missing package is a recorded result. For a reviewed local SDL source tree try

    cmake -S .port/vendor/SDL -B .port/sdl -DCMAKE_TOOLCHAIN_FILE="$PSPDEV/psp/share/pspdev.cmake" -DCMAKE_INSTALL_PREFIX="$PWD/.port/prefix" -DCMAKE_BUILD_TYPE=Release
    cmake --build .port/sdl
    cmake --install .port/sdl --prefix "$PWD/.port/prefix"

Inspect install rules for absolute destinations first. No global package manager. Use B's create_pbp_file pattern, cross-link with C++ driver for EDMS/synth, inspect undefined symbols, section sizes and unwanted host paths. Try pspgu, pspge, pspdisplay, pspctrl, pspaudio only as required by individual probes. Confirm names/order against installed samples.

## Service decisions and probe protocol

D confirms the port and build recipe, flags dialogs and keyboard as unfinished. C lists SDL2. Neither verifies an exact PSP package version. PSPDEV examples with SDL3-style signatures cannot verify SDL2. Capture SDL_GetVersion, available driver names, compiled SDL_config macros, each return code and SDL_GetError on failure in separate probe runs. Every row remains unverified on target.

|Desktop dependency|Experiment and decision|
|---|---|
|Shock.c SDL_Init, window, renderer, GL, swaps|Try an isolated SDL video-only binary, log actual mode and resize results. Exclude all from production. Native GU alone owns display. Test non-video SDL initialization before/after GU and compare 1,000 frames for corruption.|
|ShockBitmap.c RGBSurface and palette|Try 8-bit software surface without video, pitched blit, palette change and free. Compare CRC against host. Keep only passing CPU operations or provide indexed storage.|
|sdl_events.c keyboard, wheel, relative mouse|Probe SDL_NumJoysticks and event axes separately. Use F's sceCtrlSetSamplingMode and sceCtrlPeekBufferPositive with SceCtrlData in production. Compare taps with buffered reads, measure lost edges. No dependency on desktop input emulation.|
|TickCount, Xmi.c|Time SDL_GetTicks/Delay across suspend, thread creation, mutex contention, join and stack high water. Compare native system-time and kernel thread candidates against installed headers. Prefer single-owner sequence updates if thread test fails.|
|SDLSound.c and cutsloop.c|Enumerate playback drivers, open one callback device, record obtained rate, latency, stream conversion, pause/reopen and underruns. Probe mixer separately. If unavailable use H's sceAudioChReserve, sceAudioOutputBlocking on dedicated output thread and sceAudioChRelease. Verify block constraints before allocation. Mix SFX, speech, cutscene and music into one ring.|
|Prefs.c and RES|Avoid SDL_GetPrefPath. Probe relative stdio seek, directory case lookup, free space, flush/close, rename over existing and removal on private scratch files. Verify SDK file I/O and savedata utility headers separately before any native dialog. Prefer plain compatible saves with backup and recovery.|

Stage .port/package/PSP/GAME/Shockolate/EBOOT.PBP and adjacent res/data with separate saves and config. B describes ms0:/PSP/GAME/ deployment. First boot via PPSSPP with memory stick, config, shader cache and logs confined to .port. Record emulator version, model, backend and speed settings. Manual fallback for absent automation is cold boot, capture frame ID, exercise input, suspend/resume, exit callback and compare logs across three boots. Hardware transfer or emulator writes beyond root require separate authorization. Repeat on actual 1000 and later model, including storage removal on disposable test media. Emulator speed cannot certify timing or cache coherence.

Register exit callback per B, signal main thread, quiesce audio and GE, close files then exit. Persist bounded stage markers and last error, ELF/map and PC for psp-addr2line -e .port/psp/shock.elf ADDRESS (adjust to actual output). Check debugger availability against toolchain before promising breakpoints. Sample free and largest blocks, stack guards and list cursors. Compare timestamps around blocking operations. Record missing capabilities explicitly.
