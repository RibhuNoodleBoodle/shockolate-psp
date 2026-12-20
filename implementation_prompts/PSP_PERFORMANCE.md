# Physical PSP baseline and test procedure

Read this alongside prompts 32–39. Target the local full game in `port/psp_game`. The older `port/psp` milestone harness has different workloads. These are proposed changes. No optimization result has been measured yet.

## What the device recorded

The installed Release EBOOT matched SHA-256 `11ca6db3d2de6d4786738ac98129ca6a6f6d6d6f133a01dcd03f597cda5a5e0a`. A read-only copy of the supplied log is retained locally at `.port/logs/hardware-profile-11ca6db3.log`, SHA-256 `67d6235e597cc4d0b529eb514b708ea67ed8c495feb1b12d13a79781f6c369ab`. The summary below stands alone if that private file is absent. The owner reports 333 MHz. The log confirms 320×200 → 480×272. It does not identify the room, HUD mode or exact actions.

**2,831 presentations and 2,831 render calls across 29 windows**, records 171–199. Estimated sampled duration 144.26 seconds, throughput 19.62 FPS. Window rates span 14.4–22.7 FPS. The largest interval was 333.67 ms in the first window. Later records include 133.33 and 150.16 ms spikes. The log contains window percentiles only. A run-wide p95 cannot be recovered from them.

| Cost per presented frame | Weighted mean | Share | Range of window means |
| --- | ---: | ---: | ---: |
| Time outside measured stages | 18.32 ms | 35.9% | 15.97–25.91 ms |
| render_run | 13.41 ms | 26.3% | 8.19–29.06 ms |
| Swap including VBlank | 8.49 ms | 16.7% | 7.86–9.32 ms |
| GE completion wait | 8.14 ms | 16.0% | 8.11–8.17 ms |
| Physics | 1.68 ms | 3.3% | 1.31–2.69 ms |
| Submission | 0.91 ms | 1.8% | 0.90–0.92 ms |
| **Frame interval** | **50.96 ms** | **100%** | **44.05–69.25 ms** |

For each metric use sum(frames × metric) / sum(frames). Throughput is one million divided by the weighted mean interval in microseconds. The residual subtracts all five measured stages from that interval. Values are approximate because the logger truncates means.

| Comparison | Frames | FPS | Frame | Render | Unmeasured | GE wait + swap |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| All 15 windows with render below 10 ms | 1,626 | 22.02 | 45.42 ms | 8.84 ms | 17.34 ms | 16.71 ms |
| Consecutive slow records 190–193 | 301 | 14.96 | 66.84 ms | 25.72 ms | 21.58 ms | 16.74 ms |

Of the 21.42 ms gap, 16.88 ms is in rendering and 4.25 ms is outside the current timers. This comparison groups windows by observed costs. It cannot identify specific scenes. GE completion and swap are elapsed waits, potentially including scheduling. The sum is not a guaranteed saving. The **physical PSP target of 40 FPS** gives a 25.00 ms mean budget, a gap of 25.96 ms. Removing the entire mean render cost alone would still leave 37.55 ms. Even removing both waits entirely would leave about 34.32 ms before accounting for overlap.

## Independent performance targets

| Platform | Target | Mean frame budget | Validation |
| --- | ---: | ---: | --- |
| PPSSPP | 60 FPS nominal | 16.67 ms | One distinct gameplay frame per emulated refresh at normal speed |
| Physical PSP | 40 FPS | 25.00 ms | Sustained unique gameplay throughput on the device |

Treat these as performance goals, not frame caps. Use the same uncapped gameplay path on both. Keep the optional 30 FPS pacing mode off during target runs. The physical baseline above does not predict emulator performance. Record separate pass, miss or unverified results for each platform and scenario.

## Renderer and timing contract

* Use native PSP GU/GE for world rasterization. Keep simulation, portal visibility, picking, input and the indexed HUD on the CPU. Preserve the current software renderer as a selectable reference and recovery path. No OpenGL wrapper. Keep one owner of GE initialization, submission and display swaps.
* Introduce a full-game build option `PSP_GE_WORLD` in 34, initially OFF. Keep the existing OFF path buildable. Add a runtime software override for a GE-enabled build, document its use and expose the active mode in the log. Record unsupported features and fallback counts. Reject incomplete frames before submission or discard them safely without duplicating simulation, callbacks or game logic.
* Keep the current 320×200 world stretched to 480×272 as the initial reference and software fallback. Compare optional native 480×272 GE rendering in 37. Preserve the 320×200 logical HUD, pointer coordinates, ~96° horizontal FOV and existing vertical framing in both. Promote higher resolution only after visual and timing comparisons.
* Measure distinct completed world frames, actual displayed frames and display refreshes separately. On physical PSP at nominal 60 Hz, 40 unique frames/s can alternate one and two refreshes per frame. Judge throughput over elapsed time. Report the refresh histogram and input latency separately. A steady 30 FPS option is a separate pacing choice. Never count duplicate swaps or accelerated game time toward 40 FPS.
* From 33 onward match intervals by frame ID. Measure the critical path, queue depth, CPU work and GE completion. Never sum overlapping CPU and GE times as elapsed frame time or treat a CPU fence wait as total GPU execution time.

## Common contract

* Inspect Git status and preserve local changes. At capture, HEAD was `870c82f` and the widescreen, camera and profiler changes were local, including untracked `port/psp_game/profile.c` and `profile.h`. Check these inputs before building. Keep private assets, SDKs, captures and logs local. Work in the repository. Do not deploy, publish or change the mounted card as part of these prompts.
* Preserve HUD targeting, camera reset, the FPS counter, game timing, saves, audio and the existing 333 MHz clock. Keep desktop behavior intact. Make changes to source inputs and build wiring, never generated shims.
* Build from the root with the existing toolchain. Use distinct build paths for each comparison. The automated executable starts New Game and is for disposable emulator data only.

```sh
set -eu
mkdir -p .port/tmp .port/logs .port/home .port/cache
export TMPDIR="$PWD/.port/tmp" HOME="$PWD/.port/home" XDG_CACHE_HOME="$PWD/.port/cache"
export XDG_CONFIG_HOME="$HOME/config" XDG_DATA_HOME="$HOME/data"
export PSPDEV="$PWD/.port/sdk" PATH="$PWD/.port/sdk/bin:$PATH"
run=$(mktemp -d "$TMPDIR/perf.XXXXXX")
# From 34 onward run twice, with world=OFF and world=ON in fresh directories.
world=${world:-OFF}
for mode in ON OFF; do
  psp-cmake -G Ninja -S port/psp_game -B "$run/$mode" -DCMAKE_BUILD_TYPE=Release -DPSP_TEST_NEW_GAME="$mode" -DPSP_GE_WORLD="$world"
  cmake --build "$run/$mode" --target shockolate_psp_game -j4
  sha256sum "$run/$mode/EBOOT.PBP"
done
python3 -B port/tests/psp_game_boot.py "$run/ON/EBOOT.PBP"
```

* Compare interactive builds (PSP_TEST_NEW_GAME=OFF) against the prior interactive build on the same authorized PSP with the same save, settings and clock. Capture three matched runs each of a stationary view, turning in a complex room, HUD ↔ fullscreen, and combat with sound. Use at least 30 seconds per scenario, separate startup and transitions, and save each log before a restart. Include a short run with the overlay and periodic file output disabled using buffered results to quantify profiler overhead.
* Record build hashes, scenarios, frames, elapsed time, mean, p95, max, frame counts above 16.67/25/33.33/50/66.67 ms, stage costs, memory impact, visual checks, audio and input behavior. Compare full intervals and tails, not just a faster subroutine. Keep independent changes reversible. If hardware is unavailable, finish local tests, leave experimental paths opt-in and report hardware results as pending. Emulator timing cannot establish device speed.
