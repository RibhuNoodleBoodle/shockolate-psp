# Shockolate PSP • 2026-12-19

M01–24 passed. M25–29 gates remain pending. Next task: `implementation_prompts/25_persistence_and_preferences.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M23 (`6b490ad`..`aa37802`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–24 verified:
- M01–23 (`6b490ad`..`aa37802`): desktop baseline through M23 speech and cutscenes (`stream.h`/`stream.c`).
- M24: music sequencing (`port/music.h`, `port/psp/music.c`, `port/psp/main.c`, `port/psp/targets.cmake` + `shockolate_psp_adlmidi`, `port/psp/CMakeLists.txt`, `port/tests/M24.cmake`, `M24_TEST_EXIT=0`): real `ADLMIDI_LIB` OPL3 into M21 `PortAudioSystem` sink with bounded mutex + thread join (`join=1`), bad bank rejection (`bank_rej=1`), Theme 1->2 XMI scheduling parity (`sw=1 notes=4/2 drift_ms=1 samps=9216 crc=0x8fe25f6c`), and measured CPU cost (`DOSBox=2184 us` vs `Nuked=28910 us > 21333 us` budget on `PPSSPPHeadless v2.0.1` vs `170/1886 us` host, `downshift=1`, `1,367,356`-byte EBOOT ELF, zero `libUI_LIB.a`/OpenGL/SDL/VRAM in `shockolate_psp.map`).
- Physical PSP hardware verification remains pending authorized device availability.
