# Google Hydrogen • 33 • Overlap CPU and GE work safely

**PPSSPP targets 60 FPS (16.67 ms). Physical PSP targets 40 FPS (25.00 ms).** Measure each independently.

Implement bounded asynchronous presentation in the full game. Read [the shared contract](PSP_PERFORMANCE.md) and record 32's baseline. The old path averaged 8.14 ms waiting for GE completion and 8.49 ms in swap. Test whether overlap shortens the actual frame interval. Keep synchronized presentation selectable as the control.

1. Trace `port/psp_game/psp_shock.c::SDLDraw`, `psp_present.c::port_present_frame` and `port/psp/ge.c`. Split the existing begin, draw, finish, fence and swap work into a reusable frame API. Keep the milestone harness compatible. Use the existing indexed presenter as the first producer. Leave a world pass before overlay drawing for 34.
2. Implement two bounded frame slots with independent aligned command lists, vertex storage, staging bytes and CLUT snapshots. Track ownership from free through recording, queued, completed and displayed. Distinguish volatile main-memory staging from the two VRAM color buffers. Allow CPU preparation of the next frame while GE consumes the prior one. Never write a scanned-out buffer. Keep at most one frame ahead and apply backpressure.
3. Use real completion signals and cache writebacks. Move blocking waits to actual reuse or display dependencies. If a frame misses a refresh, retain the last complete image, count the repeat and preserve input polling. Drain on suspend, quit, mode change, renderer switch or error. Guard list capacity before emission. Restore the synchronous path on initialization failure.
4. Use 32's frame IDs to measure time spent preparing, queued, waiting for reuse, waiting for VBlank and displayed. Track input-to-display delay and peak memory. Compare synchronized and overlapping paths on the same scenes. Keep VBlank-safe display. A shorter fence followed by a longer swap is insufficient evidence of a gain.

## Acceptance

Add host tests for delayed completion, wraparound, full queues, failed submission, pause/resume and shutdown. In PPSSPP exercise a moving grid, palette changes and the full gameplay test. Check tearing, stale textures, lost input and repeated frames on hardware. Document the safe ownership API and memory budget for 34–37. Continue development using the synchronous control if overlap regresses pacing.
