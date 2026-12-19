# Shockolate PSP • 2026-12-19

M01–16 passed. M17–29 gates remain pending. Next task: `implementation_prompts/17_ai_and_collision.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M15 (`6b490ad`..`1e88634`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–16 verified:
- M01–15 (`6b490ad`..`1e88634`): desktop baseline, SDK smoke, split targets/ABI, SDL2 non-video/GU isolation, lifecycle/clock, resource paths, control classifier, pad/pointer transport, native GE display, indexed frame transport, Shockolate `2D_LIB` + `GR_LIB` canvas/fonts, bounded RES/RSD8 bitmap resources, object interpreter alignment/bounds safety, software `fr*` world frame renderer, archive & level world loading.
- M16: simulation clock and events (`port/simulation.h`, `port/psp/simulation.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, `port/tests/M16.cmake`, `M16_TEST_EXIT=0`): linked `src/GameSrc/gametime.c` (`update_state`) + `src/Libraries/DSTRUCT/Source/pqueue.c` (`shockolate_psp_sim`), preserved `game_paused`/`time_passes` pause gates, `comparator_check` questbit/questvar gating, `fr_solidfr_time`/`fr_sfx_time` decay, timed switch -> `TRAP_SCHED_EVENT` -> door open -> `DOOR_SCHED_EVENT` autoclose sequence in Citadel Level 1 (`door=3`, `trap=6`, `qv=4`, `crc=0x95909f0e`), and 16-bit `TICKS2TSTAMP` rollover (`0xFFF8 -> 0x0006`, `crc=0xbff20662`) without duplicate events, matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` with zero OpenGL/SDL/VRAM in `shockolate_psp.map`.
- Physical PSP hardware verification remains pending authorized device availability.
