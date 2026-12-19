# Shockolate PSP • 2026-12-19

M01–19 passed. M20–29 gates remain pending. Next task: `implementation_prompts/20_mini_games_and_text.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M18 (`6b490ad`..`e20b4cb`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–19 verified:
- M01–18 (`6b490ad`..`e20b4cb`): desktop baseline, SDK smoke, split targets/ABI, SDL2 non-video/GU isolation, lifecycle/clock, resource paths, control classifier, pad/pointer transport, native GE display, indexed frame transport, Shockolate `2D_LIB` + `GR_LIB` canvas/fonts, bounded RES/RSD8 bitmap resources, object interpreter alignment/bounds safety, software `fr*` world frame renderer, archive & level world loading, simulation clock and events, AI and collision (`EDMS`/`FIXPP`/`pathfind.c`/`tfdirect.c`), gameplay integration (`mainloop.c` + `port/psp/play.c`).
- M19: menus and inventory (`port/menu.h`, `port/psp/menu.c`, `port/psp/main.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/tests/M19.cmake`, `M19_TEST_EXIT=0`): boot-in-SETUP focus stack (`MAIN_MENU`, `INVENTORY`, `MAP`, `MFD`, `DIALOG`, `GAMEPLAY`, `open=6 close=5 cur=1/1`), invisible-focus blocking (`inv_blk=1`), inventory slot drag/swap + out-of-bounds cancel (`drag=1/1`), keypad `451` (`kp=451(acc=1)`), `L`/`R` scroll & MAP zoom (`zoom=3 scr=1 scroll=1/3`), right-tap inspect vs. unhandled right-tap-to-reject modal dismiss (`right=1/rej=1`), zero held-transition fire/move leakage (`leak=0/0`), native GE frame/trace (`pres=0xeb687e1b crc=0xc0da2f24`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`747,880`-byte EBOOT ELF, zero `libUI_LIB.a`/OpenGL/SDL/VRAM in `shockolate_psp.map`).
- Physical PSP hardware verification remains pending authorized device availability.
