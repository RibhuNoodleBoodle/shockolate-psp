# Shockolate PSP • 2026-12-19

M01–17 passed. M18–29 gates remain pending. Next task: `implementation_prompts/18_gameplay_integration.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M16 (`6b490ad`..`39bc9b5`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–17 verified:
- M01–16 (`6b490ad`..`39bc9b5`): desktop baseline, SDK smoke, split targets/ABI, SDL2 non-video/GU isolation, lifecycle/clock, resource paths, control classifier, pad/pointer transport, native GE display, indexed frame transport, Shockolate `2D_LIB` + `GR_LIB` canvas/fonts, bounded RES/RSD8 bitmap resources, object interpreter alignment/bounds safety, software `fr*` world frame renderer, archive & level world loading, simulation clock and events.
- M17: AI and collision (`port/actors.h`, `port/psp/actors.cpp`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, `port/psp/scene.c`, `port/psp/simulation.c`, `port/tests/M17.cmake`, `M17_TEST_EXIT=0`): linked `EDMS`, `FIXPP`, `pathfind.c`, `tfdirect.c`, and `tfutil.c` cleanly (`713,248`-byte EBOOT ELF, zero OpenGL/SDL/VRAM in `shockolate_psp.map`), verified `ARCHIVE.DAT` Level 1 + locked-door BFS blocking (`blk=0 open=3`), 56-tick `EDMS_ai_control_robot` waypoint convergence (`dist=0x00001763 crc=0xd31202d2`), closed door collision (`door=102 stop_x=0x0006f8a6`), `EDMS_beam_weapon` open hit vs wall miss (`h1=20 dmg=25 h2=0 dmg=0 hp=75`), and bounded sub-step CPU spike stability (`spike=0x07d40b1d`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1`.
- Physical PSP hardware verification remains pending authorized device availability.
