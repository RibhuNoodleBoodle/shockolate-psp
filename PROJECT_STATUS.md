# Shockolate PSP • 2026-12-19

M01–29 passed. All milestone gates M01–M29 complete (`origin/main`); awaiting user direction / physical PSP hardware verification.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M28 (`6b490ad`..`a2486b4`) pushed to `origin/main` and M29 completing the release record. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–29 verified:
- M01–28 (`6b490ad`..`a2486b4`): desktop baseline through M28 allowlist PBP packaging & protocol (`port/package.cmake`/`port/device.md`).
- M29: release record (`port/release.md`, `port/manifest.tsv`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, `port/tests/M29.cmake`, `M29_TEST_EXIT=0`): independent clean rebuild of `.port/desktop/systemshock` (`8,761,136` bytes) and two independent `.port/psp` Release builds matched staged `.port/package/PSP/GAME/SHOCKOLATE/EBOOT.PBP` bit-for-bit (`SHA256=d14955ec1178ba50d64334e0cd0c7323c441b5ee2a68bd3e842d066e9c366c6f`, `1,385,388`-byte ELF, zero `libUI_LIB.a`/OpenGL/SDL/VRAM in `shockolate_psp.map`), all `21` entries in `port/manifest.tsv` + GNU GPL v3 licenses (`COPYING.txt`, `LICENSE`) verified, clean-install `PPSSPPHeadless v2.0.1` missing-data + private-data boots passed.
- Physical PSP hardware verification remains `UNVERIFIED ON PHYSICAL HARDWARE` pending authorized device availability.
