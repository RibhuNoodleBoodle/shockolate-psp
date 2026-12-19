# Shockolate PSP • 2026-12-19

M01–15 passed. M16–29 gates remain pending. Next task: `implementation_prompts/16_simulation_clock_and_events.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M14 (`6b490ad`..`b90dd17`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–15 verified:
- M01–14 (`6b490ad`..`b90dd17`): desktop baseline, SDK smoke, split targets/ABI, SDL2 non-video/GU isolation, lifecycle/clock, resource paths, control classifier, pad/pointer transport, native GE display, indexed frame transport, Shockolate `2D_LIB` + `GR_LIB` canvas/fonts, bounded RES/RSD8 bitmap resources, object interpreter alignment/bounds safety, software `fr*` world frame renderer.
- M15: archive and level world loading (`port/world.h`, `port/psp/world.c`, `port/psp/targets.cmake`, `port/tests/M15.cmake`, `M15_TEST_EXIT=0`): linked `src/GameSrc/archiveformat.c` cleanly with bounds-checked 14-bit LZW decompression and alignment-safe `ResDecode`, opened private `ARCHIVE.DAT` via `PortPaths` + `PortResArchive`, decoded and validated Level 1 (`ver=11/27`, `open=1184`, `obj=721`, `ref=842`, `map=0xec3a1cc5`, `objs=0x6710c05d`, `fr_rend` room `0x97ca2baa`), cycled to Level 2 (`open=1090`, `obj=594`, `ref=752`, `map=0xcbe5debe`, room `0x0351ba41`), reloaded Level 1 identically, decoded `CURRSAVE.DAT` player (`PlayerLayout_M32`, `lvl=3`), rejected corrupt map (`-7`) and corrupt LZW (`-5`) without leaks, confirmed zero OpenGL/SDL/VRAM in `shockolate_psp.map`, and matched x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1`.
- Physical PSP hardware verification remains pending authorized device availability.
