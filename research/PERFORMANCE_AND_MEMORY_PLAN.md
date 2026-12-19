# Prototype budgets, entirely estimates except local file sizes

Target 30 presented frames/s, 33.33 ms each, because low-resolution indexed software drawing avoids immediate geometry conversion and permits a two-refresh budget on a nominal 60 Hz display. Verify refresh. No timing evidence yet. One CPU must also handle simulation, decompression and synthesis. A sustained miss requires profiling and renewed scope review before changing targets.

|32 MiB envelope|MiB ceiling|
|---|---:|
|Kernel, unavailable memory and uncertainty|8|
|Executable, static data, SDK, stacks|5|
|World, objects, AI, EDMS|5|
|RES decoded working set|5|
|Canvases, fonts and UI|2|
|Lists, geometry and transfers|1|
|Audio voices, ring and synth|2|
|Loading, save and decode scratch|2|
|Allocator and fragmentation reserve|2|

Measure actual free memory after linking and boot, reduce caches if lower. Enforce both 22 MiB used application ceiling and 2 MiB remaining headroom where available. Revisit on static/map overflow before importing more systems.

2,048 KiB GE envelope at proposed 512 pitch ×272 ×2 bytes = 272 KiB per buffer. Two 5650 color buffers 544, optional depth 272, two 512×256 indexed staging textures 256, palettes/alignment 16, resident tiles 704, reserve 256 KiB. Total 2,048. Verify formats and strides on device. Larger canvases require tiling or resampling, never an implicit full-size allocation.

Measured local game/app/SSHOCK/DATA/ARCHIVE.DAT 613,566 bytes and CITALOG.RES 52,721,946 bytes. Archive size is distinct from resident size. Libraries/RES/Source/resload.c:93 under src allocates prd->fsize. Trace LZW scratch, live references and largest decoded entries per scene. Stream speech by item, split only at legal decode boundaries. Index selected locale only. src/GameSrc/citres.c:80–172 allocates bitmap bytes, frsetup.c:429–449 allocates context and rows, invent.c:2485 and newmfd.c:280–314 retain backing stores. src/MacSrc/Shock.c:359–364 creates and destroys a texture each software frame. Replace that churn with fixed staging. Two 320×200 8-bit canvases consume 125 KiB before pitch. One full copy at 30 Hz costs 1.92 MB/s before padding. Avoid converted duplicates and per-frame heap allocations. Evict unlocked least-recently-used decoded items between frames, pin live references until completion. Reject oversized lengths and unwind partial loads.

Proposed milliseconds per frame including concurrent CPU work charged once — input/time 1, AI/physics/world 7, draw 12, UI/palette 3, audio 3, cache/I/O 2, GE submission/wait 3, slack 2.33. Measure active work separately from vblank. Capture ring samples per frame, flush outside measurement. Include allocations by owner, peak live bytes, largest free block, stack watermark, cache misses, draw/state counts, upload bytes, underruns, ticks and missed refreshes.

Replay same save, RNG state, control trace and clock settings on desktop, PPSSPP and device. Warm 10 s then sample 120 s three times each for idle corridor, dense combat, moving doors and transparency, cyberspace stars, map/inventory, speech plus music, palette fades and cutscenes. Separately time cold level load and 20 save/load transitions. Report median/p95/p99 and worst frame, model and clocks. Gate p95 active ≤33.33 ms, p99 ≤50 ms, zero audio underruns, zero list overruns, no retained growth after warm cycles and ≥2 MiB headroom. Track loading separately. If raster-bound try adjacent batching and visible geometry acceleration, if storage-bound prefetch measured hot IDs. Avoid gameplay culling or lossy reductions without comparison and approval.
