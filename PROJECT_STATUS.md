# Shockolate PSP • 2026-12-19

M01–06 passed. M07–29 gates remain pending. Next task: `implementation_prompts/07_control_classifier.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01 (`6b490ad`), M02 (`0e28d41`), M03 (`3089b30`), M04 (`e5f26e1`), and M05 (`d66acbb`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–06 verified:
- M01 (`6b490ad`): offline `systemshock` desktop oracle build (`port/desktop.cmake`), `M01.cmake`, and headless startup capture to `SETUP_LOOP`.
- M02 (`0e28d41`): `port/sdk.lock`, `EBOOT.PBP`, and `PPSSPPHeadless` 3/3 clean runs.
- M03 (`3089b30`): split PSP manifest (`port/psp/targets.cmake`), C+C++ link (`179,368` bytes), and host/PSP ABI vector parity (`port/tests/M03.cmake`).
- M04 (`e5f26e1`): isolated SDL2 `2.32.10` probes (`port/psp/sdl_probe.c`, `port/services.md`, `port/tests/M04.cmake`), locking 100% native GE (no GL wrapper) + `sceCtrl` for production.
- M05 (`d66acbb`): single-owner lifecycle/clock (`port/platform.h`, `port/psp/lifecycle.c`, `port/tests/M05.cmake`).
- M06: bounded read/write path adapter (`port/paths.h`, `port/psp/paths.c`, `port/tests/M06.cmake`, `M06_TEST_EXIT=0`), verifying once-per-init `res/data` case resolution, mixed-case synthetic read/seek/tell/close, traversal/bounds/missing/duplicate-case/read-only save rejections without touching originals, and host/`PPSSPPHeadless` parity.
- Physical PSP hardware verification remains pending authorized device availability.
