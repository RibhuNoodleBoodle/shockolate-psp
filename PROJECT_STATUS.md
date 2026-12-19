# Shockolate PSP • 2026-12-19

M01–27 passed. M28–29 gates remain pending. Next task: `implementation_prompts/28_package_and_device.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M26 (`6b490ad`..`c937dd8`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–27 verified:
- M01–26 (`6b490ad`..`c937dd8`): desktop baseline through M26 memory and timing (`metrics.c`/`port/benchmark.md`).
- M27: campaign regression (`port/campaign.md`, `port/tests/campaign.tsv`, `port/psp/main.c`, `port/psp/CMakeLists.txt`, `port/tests/M27.cmake`, `M27_TEST_EXIT=0`): 7-stage end-to-end trace across `DATA/ARCHIVE.DAT` L1/L2/L6/L9/L10(`cyber=1`) and `DATA/CURRSAVE.DAT` (`save=M32(lvl=3)`), late-dependency gate (`late_gate=1`), corrupt save rejection (`bad_slot=-5`), atomic reload (`rel=0xcbe5debe`), Endgame stream + restart parity between x86_64 host and `PPSSPPHeadless v2.0.1` (`1,384,332`-byte EBOOT ELF, zero `libUI_LIB.a`/OpenGL/SDL/VRAM in `shockolate_psp.map`).
- Physical PSP hardware verification remains pending authorized device availability.
