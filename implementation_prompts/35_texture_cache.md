# Google Hydrogen • 35 • Bound GE texture and palette memory

**PPSSPP targets 60 FPS (16.67 ms). Physical PSP targets 40 FPS (25.00 ms).** Measure each independently.

Implement the texture cache for 34 using [the shared procedure](PSP_PERFORMANCE.md). Trace `src/GameSrc/textmaps.c`, `cybmem.c`, RES lock and release paths, `port/psp_game/archive.c`, `psp_present.c` and `port/psp/ge.c::compute_vram_layout`. The file-handle cache has separate ownership from the GPU texture cache.

1. Produce a byte-accurate VRAM map. With the current 512-pixel stride, two 8888 buffers and 16-bit depth use 1,392,640 of 2,097,152 bytes. The remaining 704,512 bytes are an upper bound before alignment, render targets and reservations. Budget main RAM too. Reject overlaps and overflows before allocation. Keep the initial world target and later HUD surfaces in the calculation.
2. Cache immutable indexed textures in GU-compatible layouts with bounded VRAM residency and aligned main-memory backing. Key by resource identity, frame, dimensions, format and content generation. Handle padded rows, wrapping, transparent texels and animated textures. Use the existing palette conversion and CLUT generation. Distinguish palette changes from texture changes. Test lighting tables, fades and index 255 in context.
3. Pin texture and palette versions until every referencing frame completes. Evict only idle entries, invalidate on resource replacement, level change and device reset, and release all ownership on shutdown. Never retain unlocked RES pointers. Under pressure choose a safe main-memory texture or the documented renderer fallback.
4. Measure hits, misses, uploads, bytes, evictions, fence stalls and peak usage. Compare warm and cold views with identical geometry. Test swizzling only as a measured variant.

## Acceptance

Exercise a deliberately tiny cache, in-flight eviction attempts, repeated room transitions, palette cycling and suspend/resume. Verify no stale pixels, memory growth, corrupted saves or extra persistent file handles. Compare cached and uncached frame captures, report end-to-end costs and document the interface for sprites and HUD textures.
