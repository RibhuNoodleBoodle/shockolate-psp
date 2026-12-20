# Google Hydrogen • 39 • Verify 60 FPS on PPSSPP and 40 FPS on PSP

**PPSSPP targets 60 FPS (16.67 ms). Physical PSP targets 40 FPS (25.00 ms).** Measure each independently.

Implement the final benchmark and pacing controls for the full game. Read [the shared procedure](PSP_PERFORMANCE.md) and the evidence from 32–38. Both targets require distinct world frames at normal game speed.

## Measurement and pacing

1. Carry monotonic world frame IDs through GE completion and display. Count each completed ID and each newly displayed ID once. Report produced FPS, displayed FPS, repeats, drops, fallback frames, queue depth and input latency separately. Exclude warm-up and transitions only using predeclared boundaries and report them separately. Preserve stalls in timed gameplay.
2. Implement a throughput mode that presents the latest safe complete frame at VBlank without waiting unnecessarily. Allow one new frame every refresh in PPSSPP. On physical PSP at nominal 60 Hz, 40 displayed FPS can follow a one-refresh/two-refresh cadence. Do not force an identical 25 ms display interval, busy-wait, tear, accelerate simulation or cap a faster mode solely to obtain 40.
3. Offer an optional stable 30 FPS mode paced to every second refresh. Use refresh counts or absolute deadlines, recover from missed deadlines without catch-up bursts, and reset timing on pause/resume. Preserve input polling, game clock, audio and simulation. Report cadence misses separately. Keep the software override usable.
4. Add deterministic timing tests with synthetic 60 Hz refresh timestamps, 40 and 30 FPS sequences, late frames, repeated IDs, queue saturation, timer wrap, suspend and mode changes. A duplicated 20 FPS stream swapped 40 times per second must still report 20 distinct FPS. Reject a 30 FPS stream presented twice per refresh pair as a 60 FPS pass.

## PPSSPP decision

Run the interactive Release EBOOT in graphical PPSSPP at 100% speed with frameskip, auto frameskip, fast-forward and interpolation disabled. Record host CPU/GPU, emulator version, graphics backend, rendering resolution, emulated CPU settings and measured speed. Keep the headless boot test as a functional check.

Use the same stationary, turning, HUD and combat scenarios as hardware, at least three 30-second runs each. Compare unique world frame IDs presented per emulated VBlank with host wall time and emulation speed. Report FPS, p95, worst interval, duplicates and missed refreshes. A nominal 60 FPS pass requires one fresh frame per emulated refresh at full speed. Use the measured refresh period to accommodate fractional refresh rates. A 60 Hz display counter or a slowed emulator alone cannot pass. Document misses by scenario and keep the 40 FPS hardware result independent.

## Hardware decision

Run the shared matched scenarios on an authorized device. Compare the software baseline, scaled GE, native GE and optional 30 FPS pacing separately. Report at least three runs per scenario with duration, build hash, clock, settings, unique frames, mean, p95, maximum, refresh interval histogram, memory peaks and audio or input issues. Include cold boot, New Game, Continue, save/reload, suspend/resume and a sustained combat session. Keep automated PPSSPP evidence separate.

For each timed run compute throughput from distinct completions divided by elapsed seconds and report the display result alongside it. Mark the 40 FPS target met only for runs sustaining at least 40 unique completed world frames/s in normal interactive play with verified visuals and simulation. Report any display shortfall, scene-specific misses or fallback separately. Never average an easy scene into a failing one to claim success. Select the fastest validated correct default, retain software recovery and document rollback. If measurements are missing or the target is missed, state the measured gap or pending status and the next experiment.
