# Google Hydrogen • 34 • Native GE walls, floors and ceilings

**PPSSPP targets 60 FPS (16.67 ms). Physical PSP targets 40 FPS (25.00 ms).** Measure each independently.

Implement an opt-in GE world renderer for actual level geometry. Read [the renderer contract](PSP_PERFORMANCE.md) and use 33's frame API. The old render cost rose from 8.84 to 25.72 ms across the compared groups. Keep software output available for identical camera poses.

1. Trace `src/GameSrc/render.c::render_run` → `frmain.c::fr_rend` → `frclip.c` → `frpipe.c::fr_pipe_go_3` → `frterr.c::fr_draw_tile`. Inspect `src/Libraries/3D/Source/tmap.c` and `polygon.c`. Capture visible surfaces before software span drawing, while UV bases, lighting, depth and portal clip information are still available. Keep visibility, simulation and picking on the CPU. Preserve special passes and non-PSP builds.
2. Add `PSP_GE_WORLD`, a runtime software override and a bounded draw-command interface. Own copies of transient vertices. Preserve view and material IDs, winding, clip limits and ordering. Ensure the main GE path bypasses software rasterization of supported geometry. Count GE triangles, software raster calls and fallback reasons independently.
3. Draw real textured floor, ceiling, wall, slope and door surfaces as triangles using native GU/GE. Preserve perspective-correct UVs through near-plane clipping and triangulation. Reproduce portal boundaries, including nonrectangular coverage. Use the existing widened projection once. Configure depth range, comparison, clear and writes explicitly. The presenter currently disables depth testing and clears color only. Restore 2D state after the pass.
4. Start with a bounded transient texture uploader and the same material interface 35 will cache. For a controlled test view, show the GE world without an opaque software frame covering it. Until 36–37 finish unsupported content, keep incomplete views diagnostic-only and route normal play to the complete software path. Avoid replaying side effects on fallback.

## Acceptance

Test a synthetic grid plus real room views, strafing near walls, ramps, doorways, occlusion and wide screen edges. Compare deterministic camera captures and object picks against software. Verify no affine swimming, holes, back-facing walls or stale depth. Force list exhaustion and verify safe fallback. Record CPU setup time, triangle counts, GE waits and memory. Prove at least one real textured room renders from geometry with software world rasterization disabled. A fullscreen texture of the CPU-rendered room does not qualify.
