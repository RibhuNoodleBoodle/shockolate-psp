# Shockolate PSP Port — Requirements & Baseline Inventory (M01)

## Build System & Host Toolchain Versions

- **CMake**: `4.2.3` (root `CMakeLists.txt` minimum `3.28`)
- **C/C++ Compiler**: `gcc` / `g++` `15.2.0` (`Ubuntu 15.2.0-16ubuntu1`)
- **Linker**: `GNU ld (GNU Binutils for Ubuntu) 2.46`
- **Git**: `2.53.0`
- **Target PSP Toolchain** (staged locally at `.port/sdk`): `pspdev` `v20261203` (`psp-gcc (GCC) 15.2.0`, `pspsdk` at `.port/sdk/psp/sdk`)

## Source Baseline & Digests

- **Project Version**: `0.7.8-g` (`shockolate_version.h`)
- **Git HEAD at M01 start**: `c86f0f0` (source baseline `dc3529780c4b14370695c4258f852b12d1424cab` with local untracked source tree)
- **Tracked Source Index**: `research/SOURCE_INDEX.tsv` (`sha256: 38a2184ec6582fa6d34f682b7aab7c0e9523010c8bcfc20bb56bca983a7e0cd0`)
- **Key Inspected Files**:
  - `CMakeLists.txt`: `sha256: 147f6f896c5450b7f25fe82be5bea64c7c2365724ca8012f75baa31adb07a2f7`
  - `src/Libraries/SND/Source/lgsndx.h`: `sha256: 942a49741b0e97e8ac78250287eea8b7809ea59f023ae4d2418cc81b51181270`
  - `src/MacSrc/Shock.c`: `sha256: 94527fca1bf8654da68cc30a96ef080b283e8c3ce07bac3047c5c428269481b8`
  - `src/MacSrc/SDLSound.c`: `sha256: 2bbea15d5cd50df87b73b53b9e2032f40ea37990b0c56924b48e1efe164afff5`

## SDL2 & SDL2_mixer Inventory

### Host SDL2 (`ENABLE_SDL2=ON`)
- **Version**: `2.32.10` (system package via `/usr/lib/x86_64-linux-gnu/cmake/SDL2/sdl2-config.cmake`)
- **Headers**: `/usr/include/SDL2/` (`SDL.h`, `SDL_version.h`, etc.)
- **Imported Targets**:
  - `SDL2::SDL2` (`/usr/lib/x86_64-linux-gnu/libSDL2.so`, used in `SDL2_LIBRARIES`)
  - `SDL2::SDL2-static` (`/usr/lib/x86_64-linux-gnu/libSDL2.a`, used privately by `SDL2_mixer-static`)
  - `SDL2::SDL2test` (`/usr/lib/x86_64-linux-gnu/libSDL2_test.a`)

### Pinned Local SDL2_mixer (`ENABLE_SOUND=BUNDLED`)
- **Version**: `2.8.2` (`release-2.8.2`, commit `b208916aed9250fe434360e6c6a95f0697bb7b01`)
- **Root-Local Source Path**: `.port/deps/SDL_mixer` (pinned via `FETCHCONTENT_SOURCE_DIR_SDL2_MIXER` in `port/desktop.cmake`)
- **Header**: `.port/deps/SDL_mixer/include/SDL_mixer.h` (`sha256: d7284c74e5abe94049b5b483084edd0980faa0050144631931a7359c14f35851`)
- **Imported Target**: `SDL2_mixer::SDL2_mixer-static` (forced static by root `CMakeLists.txt` `BUILD_SHARED_LIBS=FALSE`)

### Transitive & Optional Dependencies
- **Sound/MIDI Enabled in Desktop Oracle**:
  - `ALSA` (`libasound.so` `1.2.15.3` via `find_package(ALSA)`)
  - `ADLMIDI_LIB` (in-tree `src/Libraries/adlmidi`)
  - Ogg Vorbis decoding inside `SDL2_mixer` via `stb_vorbis`
- **Disabled Optional Features in `port/desktop.cmake`**:
  - `ENABLE_OPENGL=OFF`
  - `ENABLE_FLUIDSYNTH=OFF`
  - `SDL2MIXER_OPUS=OFF`, `SDL2MIXER_MOD=OFF`, `SDL2MIXER_MP3=OFF`, `SDL2MIXER_MIDI_FLUIDSYNTH=OFF`, `SDL2MIXER_WAVPACK=OFF` (set by `CMakeLists.txt`)
  - `SDL2MIXER_SAMPLES=OFF`, `SDL2MIXER_VENDORED=OFF` (set by `port/desktop.cmake`)

## Ownership & Platform Decisions

1. **Missing Mixer Risk with `ENABLE_SOUND=OFF`**: `src/Libraries/SND/Source/lgsndx.h:31` unconditionally includes `<SDL_mixer.h>`, causing compilation to fail even when `ENABLE_SOUND=OFF` unless `SDL_mixer.h` is provided. `port/desktop.cmake` enables `ENABLE_SOUND=BUNDLED` with a pinned root-local `SDL2_mixer` 2.8.2 checkout so `USE_SDL_MIXER=1` and `<SDL_mixer.h>` are consistently satisfied offline.
2. **Containment**: All third-party dependencies, SDKs, caches, and build trees remain inside `.port/` under the project root; desktop defaults in `CMakeLists.txt` remain untouched.
