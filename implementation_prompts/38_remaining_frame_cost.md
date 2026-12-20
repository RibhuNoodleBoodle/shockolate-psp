# Google Hydrogen • 38 • Optimize remaining CPU work after GE integration

**PPSSPP targets 60 FPS (16.67 ms). Physical PSP targets 40 FPS (25.00 ms).** Measure each independently.

Read [the physical baseline and common test procedure](PSP_PERFORMANCE.md) and results from 32–37. Implement the largest remaining reproducible improvement. The original residual was 18.32 ms per frame, reaching a window mean of 25.91 ms. Its cause must come from the expanded profiler. Physics averaged 1.68 ms and submission 0.91 ms, so avoid spending this pass on those unless new results change the ranking.

## Select a fix from the measurements

Rank stages by contribution to typical frames and slow frames independently. Use matched A/B trials to isolate one variable at a time. Apply the relevant branch below or follow stronger direct evidence.

* **UI or input** — Inspect `src/GameSrc/mainloop.c`, `gameloop.c` and `port/psp_game/psp_events.c`. Count event pumps, redundant cursor work, inventory/MFD draws and waits. Restrict redraws to changed regions only if focus, animation, palette invalidation, pointer capture and menu transitions remain correct.
* **Audio scheduling** — In `port/psp_game/psp_sound.c`, quantify time in MusicCallback, AudioStreamCallback, voice mixing and the shared semaphore. Blocking audio output runs on the mixer thread. Avoid adding worker elapsed time to main-thread frame time. Test music-only and SFX-only diagnostic toggles. If contention is proven, shorten lock scope with safe buffer lifetimes. If voice mixing dominates, benchmark fixed-point stepping against the per-sample double path. Verify pitch, loops, clipping, underruns, voice handoff and suspend/resume with audio enabled.
* **Simulation** — Split AI, gamesys, animation, and object cleanup. Remove repeated work with explicit invalidation. Keep tick advancement, control response, save state and collision outcomes stable. Never skip simulation ticks to raise the counter.
* **Storage or profiler spikes** — Correlate outliers with `archive.c` evictions, resource reads, `profile.c::report` and `psp_shock.c::psp_boot_trace`. Count the cost of report writes in the following interval. Buffer routine summaries, keep fatal breadcrumbs available, and preserve the bounded archive cache. Test cold and warm runs. Explain startup spikes separately from sustained slowdowns.

* **GE submission on the CPU** — Measure visibility traversal, vertex conversion, clipping, state changes, cache misses, texture uploads and waits for free frame slots. Batch only compatible opaque work, reuse stable geometry and avoid recomputing transforms. Verify dynamic doors, picking and transparency. Check for a second software world draw or unnecessary readback before reducing simulation work.

## Verify the combined build

Run the original baseline, each retained change separately and the combined build using the shared procedure. Keep the same test route, settings, clock and profiler policy. Include a high-motion test with audio and a quiet stationary view. Report frame counts, weighted FPS, frame-time distribution, latency, memory usage, visual correctness and audio behavior. Use raw frame data to distinguish stalls from missed refresh deadlines. Never add independent speedups to predict the combined FPS.

Supply an updated bottleneck ranking, per-scenario before/after table, exact build hashes and rollback switches. Document what actually moved the frame budget toward 16.67 ms on PPSSPP and 25.00 ms on hardware. If the target remains out of reach, quantify the gap and propose the next measured experiment. Hand the fastest correct variants and the reference to 39. Retain the normal interactive build separately from automated test binaries. Mark hardware claims pending wherever matched device evidence is absent.
