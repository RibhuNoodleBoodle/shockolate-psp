# Shockolate PSP • 2026-12-19

M01–03 passed. M04–29 gates remain pending. Next task: `implementation_prompts/04_sdl2_compatibility.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01 (`6b490ad`) and M02 (`0e28d41`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–03 verified:
- M01 (`6b490ad`): offline `systemshock` desktop oracle build (`port/desktop.cmake`), `M01.cmake`, and headless startup capture to `SETUP_LOOP`.
- M02 (`0e28d41`): `port/sdk.lock`, `EBOOT.PBP`, and `PPSSPPHeadless` 3/3 clean runs.
- M03: `port/psp/targets.cmake` split PSP manifest (`shockolate_psp_lg`, `shockolate_psp_fix`), generated `shockolate_version.h` (`Shockolate 0.7.8-g`), C+C++ link with `-fno-exceptions -fno-rtti` (ELF 179,368 bytes, clean map), byte-for-byte match between host and `PPSSPPHeadless` `abi.cpp` vectors (signed char, widths, alignment, little-endian, odd-offset packed loads, fixed arithmetic), and `-DSHOCKOLATE_ABI_TEST_WRONG_WIDTH` compile failure (`port/tests/M03.cmake`, `M03_TEST_EXIT=0`).
- Physical PSP hardware verification remains pending authorized device availability.
