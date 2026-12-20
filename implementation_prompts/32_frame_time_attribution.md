# Google Hydrogen • 32 • Account for the missing frame time

**PPSSPP targets 60 FPS (16.67 ms). Physical PSP targets 40 FPS (25.00 ms).** Measure each independently.

Implement the profiler changes and analysis tool now. Read [the baseline and shared checks](PSP_PERFORMANCE.md). Of 50.96 ms per frame, 18.32 ms falls outside existing timers. Its source is unknown. Preserve the original metrics for comparison.

1. Trace `src/GameSrc/mainloop.c::mainloop_step`, `gameloop.c::game_loop`, `port/psp_game/psp_shock.c::SDLDraw`, `psp_present.c` and `profile.c`. Account from one successful swap to the next, including work after presentation, callbacks and report I/O. Confirm which main loop is linked in the full-game map. Exclude startup, suspend, pauses and failed presentations from steady-state samples and count each separately. Tag HUD, fullscreen, cyberspace, mode changes and nested presentations.
2. Implement mutually exclusive wall-time buckets for input/UI, update_state, AI, gamesys/animation, inventory/MFD/meters, music and sound updates, palette, cursor/zoom, callbacks, reporting and remaining gaps. Retain render, physics, submission, fence and swap. Use wrap-safe timestamps and handle early returns. Give sub-stages inclusive labels only when excluded from the additive total. Do not count worker CPU time twice.
3. Measure thread scheduling separately if available. In `psp_sound.c`, record mixer work, music callback and semaphore waits separately from the worker's blocking output. Check how often `kb_look_next` enters its conditional blocking loop. Its 16 ms sleep alone does not establish a per-frame delay. Count archive reopen events in `archive.c` and log writes. Correlate them with slow frames.
4. Keep fixed-size samples or histograms and a bounded list of the slowest frames with stage breakdowns. Tag the first frame after a report. Include time spent sorting, opening, writing and closing the log. Preserve the FPS overlay. Avoid per-frame file writes, heap allocation and logging recursion.
5. Add a standard-library Python analyzer under `port/tests/` accepting a log path. Parse legacy and extended records, report weighted results, tagged scenario totals, missing samples and outliers. Only compute aggregate percentiles from raw samples or documented histograms. Test unequal window sizes, a short last window, clock wrap, pause, malformed lines and double counting.

6. Prepare for the native GE renderer. Assign monotonic IDs at the gameplay render boundary, carry them to submission, completion and display, and count repeated presentations, dropped frames and software fallbacks separately. Collect separate baseline traces against both frame budgets. Measure main view, auxiliary views and HUD composition separately inside render_run. Record current memory and list high-water marks before adding GE buffers.

## Acceptance

Reproduce 2,831 frames, 19.62 FPS and 18.32 ms residual from the supplied capture when available. On new traces, demonstrate that stage sums reconcile with total intervals within timer rounding. Aim for under 5% unexplained time, explicitly identify what remains and report instrumentation cost. Include one ranked slow-frame breakdown and one typical breakdown. Pass the shared checks and hand the results to 33–39. Retain evidence even when a suspected cause is ruled out.
