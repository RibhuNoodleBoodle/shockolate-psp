# Shockolate PSP — Renderer Profile Decision (M22)

## Architecture & Source Trace

- **Desktop reference (`src/MacSrc/OpenGL.cc:707,770`)**: Desktop Shockolate issues immediate-mode textured triangles (`glBegin(GL_TRIANGLE_STRIP)`, `draw_vertex`, `opengl_bitmap`, per-vertex shader attributes, `GL_RGBA` uploads) on top of 3D world polygon traversal (`src/GameSrc/frpipe.c`). PSP hardware has **no programmable shaders** and **no desktop OpenGL**, and M04 confirmed SDL2 PSP video claims `sceGuInit`.
- **PSP native GE path (`port/psp/present.c`, `port/psp/scene.c`, `port/psp/canvas.c`, `port/psp/ge.c`)**:
  - Software `fr_render` (`3D_LIB` + `fr*`) renders the dense 3D Citadel world directly into the 320×200 indexed framebuffer (`64,000` active bytes).
  - `2D_LIB` + `GR_LIB` draws HUD status bar, MFD panels, synth font text, and cursor onto the same 320×200 indexed canvas (`5` HUD state transitions).
  - Native `sceGu` uploads **1 texture per frame** (`strips=1`) in `GU_PSM_T8` (`512×256×1 = 131,072` staged bytes) + `1,024`-byte `ABGR8888` CLUT (`st_pres=3` GE transitions) scaled to `dst=(22,0,435x272)` in 2 MB eDRAM (`1,392,640` bytes double-buffered `GU_PSM_8888` + display list).
  - Retained working fallback: `PORT_PRESENT_MODE_CPU16_FALLBACK` (`GU_PSM_5551`, `512×256×2 = 262,144` bytes/frame) shares the identical strip pipeline and produces bit-identical `indexed_crc32` (`0x16e46d57`).

## Incomplete Trace & Premature Optimization Guard

`port/psp/ge_metrics.c` enforces `gm_validate_and_evaluate`:
1. Rejects (`PORT_GM_ERR_INCOMPLETE = -3`, `rej=3`) any trace missing dense world timing, HUD overlay timing, T8 present upload stats, CPU16 fallback verification, zero state transitions, or fallback CRC mismatches.
2. Enforces `perf_signoff_blocked = true` (`db_blk=1`) whenever GE present time exceeds `4,000 us/frame` (`PORT_GM_DRAW_BOUND_US`) or GE state transitions exceed `64/frame`, blocking dependent performance signoff until an isolated ordered batch experiment is reviewed and approved.

## Measurements (`port_ge_metrics_run_self_test`, 12 frames, 320×200 -> 480×272)

|Target|World (us/f)|HUD (us/f)|T8 Present (us/f)|CPU16 Fallback (us/f)|Total T8 (us/f)|30 Hz / 60 Hz|Upload T8 / CPU16 / CLUT (B)|Strips / GE States|Indexed CRC32|
|---|---|---|---|---|---|---|---|---|---|
|x86_64 host|`2436`|`10`|`10624`|`6949`|`13070`|PASS / PASS|`131072` / `262144` / `1024`|`1` / `3`|`0x16e46d57`|
|`PPSSPPHeadless v2.0.1`|`16535`|`94`|`64164`|`46578`|`80793`|BLOCKED / BLOCKED|`131072` / `262144` / `1024`|`1` / `3`|`0x16e46d57`|

## Decision (Draw-Bound Triggered -> Dependent Performance Signoff Blocked)

- **Working paths retained**: Keep `PORT_PRESENT_MODE_T8_CLUT` as default and retain `PORT_PRESENT_MODE_CPU16_FALLBACK` (`fallback=CPU16_OK`, identical `crc=0x16e46d57`). Neither path is replaced prematurely.
- **Finding**: Dense world software rendering (`16.5 ms/f` in `PPSSPPHeadless`, `2.4 ms/f` on host) fits inside a 30 Hz frame budget by itself, and HUD (`94 us/f` / `10 us/f`) is negligible, whereas `port_present_frame` (`64.2 ms/f` in `PPSSPPHeadless`, `10.6 ms/f` on host) triggered `draw_bound = 1` / `db_blk = 1` (`route=BATCH_EXPERIMENT`) due to per-frame `512 KB` staging clear, unconditional host/GE CRC32 hashing, and `sceDisplayWaitVblankStart` synchronization inside `port_ge_end_frame`.
- **Dependent Performance Signoff Status**: **BLOCKED** pending approval and M26 evaluation of the isolated batch experiment below (and authorized physical PSP timing).
- **Isolated Ordered Batch Experiment Specification (Pending Approval, Fallback Preserved)**:
  1. Keep `port_present_frame` (`T8_CLUT` + `CPU16_FALLBACK`) untouched behind an opt-in experiment flag.
  2. Restrict GE upload staging & writeback strictly to the active `320×200` (`512×200` pitch stride = `102,400` bytes vs `524,288`-byte full `512×512` `memset`), skip unconditional pixel CRC32 computation in production present mode, and measure non-blocking `sceGuFinish` vs VBlank swap separately on physical PSP hardware before approving any default path replacement.
