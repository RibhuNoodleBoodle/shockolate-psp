# Shockolate PSP • 2026-12-19

M01–05 passed. M06–29 gates remain pending. Next task: `implementation_prompts/06_resource_paths.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01 (`6b490ad`), M02 (`0e28d41`), M03 (`3089b30`), and M04 (`e5f26e1`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–05 verified:
- M01 (`6b490ad`): offline `systemshock` desktop oracle build (`port/desktop.cmake`), `M01.cmake`, and headless startup capture to `SETUP_LOOP`.
- M02 (`0e28d41`): `port/sdk.lock`, `EBOOT.PBP`, and `PPSSPPHeadless` 3/3 clean runs.
- M03 (`3089b30`): split PSP manifest (`port/psp/targets.cmake`), C+C++ link (`179,368` bytes), and host/PSP ABI vector parity (`port/tests/M03.cmake`).
- M04 (`e5f26e1`): isolated SDL2 `2.32.10` probes (`port/psp/sdl_probe.c`, `port/services.md`, `port/tests/M04.cmake`), confirming non-video SDL2 + GU isolation (`sceGuInit` in `sdl_video_probe.map`).
- M05: `port/platform.h` + `port/psp/lifecycle.c` single-owner lifecycle, PSP exit/power callback queue, 64-bit `100/357` tick conversion across wrap boundaries, reverse unwind on failed start, idempotent suspend/resume/stop, and long-stall clamping (`M05_TEST_EXIT=0`, host/`PPSSPPHeadless` parity + live `sceKernelGetSystemTimeWide` ticks).
- Physical PSP hardware verification remains pending authorized device availability.
