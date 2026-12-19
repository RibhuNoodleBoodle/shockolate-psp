# Shockolate PSP • 2026-12-19

M01–04 passed. M05–29 gates remain pending. Next task: `implementation_prompts/05_lifecycle_and_clock.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01 (`6b490ad`), M02 (`0e28d41`), and M03 (`3089b30`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–04 verified:
- M01 (`6b490ad`): offline `systemshock` desktop oracle build (`port/desktop.cmake`), `M01.cmake`, and headless startup capture to `SETUP_LOOP`.
- M02 (`0e28d41`): `port/sdk.lock`, `EBOOT.PBP`, and `PPSSPPHeadless` 3/3 clean runs.
- M03 (`3089b30`): split PSP manifest (`port/psp/targets.cmake`), C+C++ link (`179,368` bytes), and host/PSP ABI vector parity (`port/tests/M03.cmake`).
- M04: isolated SDL2 `2.32.10` probes (`port/psp/sdl_probe.c`, `port/services.md`, `port/tests/M04.cmake`, `M04_TEST_EXIT=0`): zero SDL3 linkage, non-video services (`timer`, `joystick`, `audio`, `INDEX8` surface/palette, `thread/mutex`) and failure unwind (`was_init=0x0`) verified in `PPSSPPHeadless` `v2.0.1` with clean return to hello; isolated video probe confirmed `sceGuInit` GU claim in `sdl_video_probe.map`, locking native GU + `sceCtrl` for production.
- Physical PSP hardware verification remains pending authorized device availability.
