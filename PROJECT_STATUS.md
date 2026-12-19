# Shockolate PSP • 2026-12-19

M01–28 passed. M29 gate remains pending. Next task: `implementation_prompts/29_release_record.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M27 (`6b490ad`..`e3ccac7`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–28 verified:
- M01–27 (`6b490ad`..`e3ccac7`): desktop baseline through M27 campaign regression (`port/campaign.md`/`port/tests/campaign.tsv`).
- M28: package and device (`port/package.cmake`, `port/device.md`, `port/psp/main.c`, `port/psp/CMakeLists.txt`, `port/tests/M28.cmake`, `M28_TEST_EXIT=0`): clean allowlist PBP staging in `.port/package/PSP/GAME/SHOCKOLATE/` (`EBOOT.PBP`, `COPYING.txt`, `LICENSE`, `README.md`, `DATA/README_DATA.txt`), `EBOOT.PBP` `SHA256=888bd3a3ca36114a44444544063b346257e6e5576888029b9d88fa8ad33ebf5d`, zero commercial data staged, missing-data clean exit (`DATA_CHECK: MISSING`) plus 3 identical cold boots on private `DATA/` in `PPSSPPHeadless v2.0.1` (`1,385,388`-byte EBOOT ELF, zero `libUI_LIB.a`/OpenGL/SDL/VRAM in `shockolate_psp.map`).
- Physical PSP hardware verification remains `UNVERIFIED ON PHYSICAL HARDWARE` pending authorized device availability.
