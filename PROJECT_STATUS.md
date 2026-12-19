# Shockolate PSP • 2026-12-19

M01–22 passed. M23–29 gates remain pending. Next task: `implementation_prompts/23_speech_and_cutscenes.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M21 (`6b490ad`..`bfdfb1a`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–22 verified:
- M01–21 (`6b490ad`..`bfdfb1a`): desktop baseline through M21 `sceAudioSRCChReserve` 48 kHz stereo SFX single sink.
- M22: renderer profile decision (`port/psp/ge_metrics.c`, `port/renderer-decision.md`, `port/psp/main.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/tests/M22.cmake`, `M22_TEST_EXIT=0`): dense world (`world_us=2436` host / `16535` PSP) + HUD (`10` / `94`) + T8/CPU16 present (`t8_us=10624` / `64164`, `cpu16_us=6949` / `46578`), exact `GM_PROFILE` parity (`route=BATCH_EXPERIMENT fallback=CPU16_OK t8_bytes=131072 cpu16_bytes=262144 clut=1024 strips=1 st_hud=5 st_pres=3 rej=3 db_blk=1 crc=0x16e46d57`, `779,400`-byte EBOOT ELF, zero `libUI_LIB.a`/OpenGL/SDL/VRAM in `shockolate_psp.map`), dependent perf signoff blocked until isolated batch experiment in `port/renderer-decision.md` is evaluated on hardware.
- Physical PSP hardware verification remains pending authorized device availability.
