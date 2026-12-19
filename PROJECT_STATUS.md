# Shockolate PSP • 2026-12-19

M01–26 passed. M27–29 gates remain pending. Next task: `implementation_prompts/27_campaign_regression.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M25 (`6b490ad`..`8775bed`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–26 verified:
- M01–25 (`6b490ad`..`8775bed`): desktop baseline through M25 persistence & preferences (`storage.h`/`storage.c`).
- M26: memory and timing (`port/psp/metrics.c`, `port/benchmark.md`, `port/psp/main.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/tests/M26.cmake`, `M26_TEST_EXIT=0`): ELF+BSS `4,746,413` bytes (`< 5 MiB`), GE `1,360 KiB` VRAM + `256 KiB` DL, fragmentation churn + OOM unwind (`frag_churn=1152KiB oom=1 cam_oom=1`), LRU decoded-tile cache optimization (`alloc=144->8 hits=140/144 crc=0x77112233`, `tile_avg=858->23 us` host / `5678->159 us` PSP), active scene `p50=14601 p95=16746 max=17686 us` in `PPSSPPHeadless v2.0.1` (`1,381,228`-byte EBOOT ELF, zero `libUI_LIB.a`/OpenGL/SDL/VRAM in `shockolate_psp.map`).
- Physical PSP hardware verification remains pending authorized device availability.
