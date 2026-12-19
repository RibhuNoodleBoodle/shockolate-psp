# Shockolate PSP • 2026-12-19

M01 Desktop baseline passed. M02–29 gates remain pending. Next task: `implementation_prompts/02_sdk_smoke.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with planning checkpoint c86f0f0 on `main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (including staged `pspdev` v20261203 at `.port/sdk` and `SDL_mixer` 2.8.2 at `.port/deps/SDL_mixer`) are local untracked inputs.

M01 verified:
- `cmake -S . -B .port/desktop -C port/desktop.cmake -DFETCHCONTENT_FULLY_DISCONNECTED=ON` and `cmake --build .port/desktop --target systemshock -j4` succeeded offline (`BUILD_EXIT=0`).
- `cmake -P port/tests/M01.cmake` passed (`TEST_EXIT=0`), confirming offline relink, actionable missing-dependency failure, `ENABLE_SOUND=OFF` failure at `src/Libraries/SND/Source/lgsndx.h:31`, and headless startup to `SETUP_LOOP` (`Showing main menu, starting game loop`) in `.port/logs/M01.startup.log` using `game/app/SSHOCK/DATA`.
- PSPDEV v20261203 (`psp-gcc` 15.2.0) is installed locally at `.port/sdk`. Target PPSSPP / hardware checks begin in M02 (`ppsspp` not yet installed on host; check availability during M02).
