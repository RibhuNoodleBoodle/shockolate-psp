# Shockolate PSP • 2026-12-19

M01–18 passed. M19–29 gates remain pending. Next task: `implementation_prompts/19_menus_and_inventory.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M17 (`6b490ad`..`623c25b`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–18 verified:
- M01–17 (`6b490ad`..`623c25b`): desktop baseline, SDK smoke, split targets/ABI, SDL2 non-video/GU isolation, lifecycle/clock, resource paths, control classifier, pad/pointer transport, native GE display, indexed frame transport, Shockolate `2D_LIB` + `GR_LIB` canvas/fonts, bounded RES/RSD8 bitmap resources, object interpreter alignment/bounds safety, software `fr*` world frame renderer, archive & level world loading, simulation clock and events, AI and collision (`EDMS`/`FIXPP`/`pathfind.c`/`tfdirect.c`).
- M18: gameplay integration (`port/psp/play.c`, `port/psp/main.c`, `src/GameSrc/mainloop.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/tests/M18.cmake`, `M18_TEST_EXIT=0`): wired Shockolate `mainloop.c` mode dispatch + single generation-gated pump, separate motion/look feeds, native GE `SDLDraw` frame sink (`draw=82 pres=0x64832873`), `ARCHIVE.DAT` Level 1 fixture (`transitions=3 setup=2 game=80 dup_blk=4`), and verified exact action-count parity (`move=2 cyb=2 jmp=1 lean=2 stance=4 lnt=2 wpn=2 use=2/1 atk=4/1(hp=0) pse=8 order=0x69c9e589 trace=0xf7c2301e`) matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`734,040`-byte EBOOT ELF, zero OpenGL/SDL/VRAM in `shockolate_psp.map`).
- Physical PSP hardware verification remains pending authorized device availability.
