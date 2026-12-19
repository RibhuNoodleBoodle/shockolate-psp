# Snapshot and baseline

2026-12-19 • main at dc3529780c4b14370695c4258f852b12d1424cab, origin/main locally aligned, origin git@github.com:RibhuNoodleBoodle/shockolate-psp. Only LICENSE and README.md were tracked, both modified. Untracked .clang-format, .github/, .gitignore, CMakeLists.txt, COMPILING.md, COPYING.txt, master prompt, ShockMac.sit, build.zig, cmake/, externals/, shaders/, src/. Untracked game/ appeared during review. Preserve all. A clone of that commit cannot reproduce this audit.

SOURCE_INDEX.tsv fingerprints 802 inputs including the whole src tree, build support, shaders and archival file. Last column maps matching tokens to line numbers including conditionals, SDL, GL, mixer, mouse/key, file and allocation calls. Lexical coverage includes inactive branches and comments (especially historical .asm names). Targeted manual tracing below covers active paths of interest. Neither exhaustive semantic coverage nor an executable call graph is claimed. No active network transport, dynamic plugin loader, SDL gamepad path or mandatory SIMD/inline assembler established by the scan. Verify linked dependencies and compiler output separately. Treat vintage Mac code, packed data, conditional debug and example paths as unproven.

## Build graph and experiments

COMPILING.md lists Linux, Windows, macOS and Zig 0.17.x or newer (zig build, zig build run), alongside legacy CMake. See .github/workflows/main-build.yml and build.zig before changing either. CMakeLists.txt:1–49 requires 3.28, C99, C++11, signed char and relaxed aliasing. Lines 51–184 select GL/GLEW where applicable, SDL2 2.32.10, mixer 2.8.2, pinned FluidSynth and optional ALSA. Bundled dependencies use FetchContent. Lines 185–208 generate shockolate_version.h from a template using Git describe (observed 0.7.8-g). src/Libraries/CMakeLists.txt builds engine libraries including ADLMIDI. Root lines 371–487 define gated examples including FixTest and BitmapTest, systemshock, GAME_LIB and sanitizer support. Example executables require separate evaluation as tests.

Offline commands from root, with HOME and TMPDIR redirected to the respective newly created build directory. Raw logs retained locally, build trees excluded from publication.

    cmake -S . -B research/baseline -DFETCHCONTENT_FULLY_DISCONNECTED=ON
    cmake -S . -B research/host -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DENABLE_SDL2=ON -DENABLE_SOUND=OFF -DENABLE_FLUIDSYNTH=OFF -DENABLE_OPENGL=OFF
    cmake --build research/host -j4

First failed at CMakeLists.txt:156 applying options to absent libfluidsynth (configure.log). Second configured with GNU 15.2 and system SDL2 2.32.10. Build failed at src/Libraries/SND/Source/lgsndx.h:31 missing SDL_mixer.h (host.log). pkg-config lacked SDL2_mixer and fluidsynth. Chained ctest never ran. No Zig, runtime or PSP success inferred. Keep failed directories as evidence.

## Runtime map

Paths below relative to src/. MacSrc/Shock.c:145–211 main logs, parses data path, initializes Mac services and preferences, loads hotkeys/motion and mods, init_all, setup_init, palette, splash, SETUP_LOOP, mainloop then bio/music cleanup. Lines 228–291 initialize SDL video/timer/audio, GL attributes, gr mode and bitmaps, GL-capable window, palette, screen, SDL renderer and GL context path with atexit cleanup. Simply toggling GL leaves desktop dependencies.

GameSrc/mainloop.c:93–164 owns mode enter/exit tables. TickCount → conditional input_chk → pump_events → current loop → pending switch → MousePollProc and zoom → SDLDraw → erase zoom. GameSrc/gameloop.c:87 onward gates updates on pause/time, dispatches music AI, update_state, ai_run, gamesys_run, animations, wares and render_run. GameSrc/tickcount.c multiplies SDL milliseconds by 100 before division by 357 (~280 Hz despite comment). Test intermediate overflow near 11.93 hours. Preserve simulation time independently of presentation.

GameSrc/init.c and citres.c feed Libraries/RES/Source directory, LZW and format handlers into bitmap, object, map and string users. GameSrc/gamewrap.c:75–109,184 and saveload.c:82–170,300,735 handle versioned player data, objects and maps. trigger.c and schedule.c implement game events. Libraries/EDMS, FIX, FIXPP, DSTRUCT and RND underpin simulation. Libraries/3D and 2D feed software canvases alongside MacSrc/OpenGL.cc hooks. See graphics and input plans for callbacks. MacSrc/SDLSound.c:18–89 couples device, mixer and music hook. MacSrc/Xmi.c:677–711 creates a thread, with mutex use throughout and shutdown at 822. MusicSrc/MusicDevice.c and Libraries/adlmidi are separate device/synth concerns. GameSrc/cutsloop.c:37–187 owns a further stream and pause/free sequence.

README.md:34–59 expects res/data alongside the executable or a res override, plus .res and .dat mods. game/app/SSHOCK/DATA is a local candidate corpus only. Validate case, completeness and edition before staging private fixtures. MacSrc/Prefs.c:139,612 calls SDL_GetPrefPath. Replace desktop path discovery, mod arguments and writable current-save locations explicitly. See portability matrix for test owners.
