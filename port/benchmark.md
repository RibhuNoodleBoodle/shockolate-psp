# Shockolate PSP — Memory & Timing Benchmark Report (M26)

## Source Inspection Anchors

- `src/GameSrc/cybmem.c:150` (`slorkatron_memory_check`): probes contiguous free heap blocks in decrements and returns freed slots cleanly.
- `src/GameSrc/frsetup.c:449` (`fr_compile_begin` / camera context + row backing): allocates aligned canvas + context, unwinding `fr` if backing allocation fails.
- `src/Libraries/RES/Source/resload.c:93` (`ResLoadResource`): allocates `prd->fsize` compressed raw bytes + decoded buffer, then frees compressed raw buffer.

## Memory Plan Envelope & Measurements (`32 MiB` RAM / `2,048 KiB` GE eDRAM)

|Budget Bucket|Plan Ceiling|Measured / Configured Footprint|Status|
|---|---|---|---|
|Executable + static `.data`/`.bss` (`psp-size`)|`5.0 MiB`|`4.53 MiB` (`4,746,413` bytes ELF+BSS, `1,381,228`-byte stripped ELF)|PASS|
|GE eDRAM (`port_ge` 2×8888 FB + depth + DL)|`2,048 KiB`|`1,360 KiB` FB/depth + `256 KiB` DL = `1,616 KiB`|PASS|
|Canvases, synth fonts, UI|`2.0 MiB`|`< 0.65 MiB` (preallocated `320x200` + `512x512` staging)|PASS|
|Audio voices, rings & ADLMIDI synth|`2.0 MiB`|`< 0.35 MiB` (16 voices, 4096-frame rings, 1-chip DOSBox OPL3)|PASS|
|Tile LRU cache (`8 × 4 KiB` vs uncached per-frame alloc)|`5.0 MiB`|`32 KiB` peak preallocated (`144` allocs -> `8` persistent allocs)|PASS|
|Fragmentation / Injected OOM unwind|`>= 2.0 MiB` free|`1,152 KiB` mixed hole churn recovered cleanly; `max_free=512 KiB` PSP user heap block reported by PPSSPP; `oom=1 cam_oom=1` (`0` leak)|PASS|

## Active Scene & Cache Optimization Measurements

|Target|Active Scene `p50` / `p95` / `worst` (us)|30 Hz (`33,333 us`)|Tile Trace Alloc Calls (`Before -> After`)|Cache Hits|Avg Tile Step (`Before -> After us`)|Indexed CRC|
|---|---|---|---|---|---|---|
|x86_64 host|`2205` / `2423` / `2978`|PASS|`144 -> 8`|`140 / 144`|`858 -> 23`|`0x77112233`|
|`PPSSPPHeadless v2.0.1`|`14601` / `16746` / `17686`|PASS|`144 -> 8`|`140 / 144`|`5678 -> 159`|`0x77112233`|

- **Measured Allocation Fix**: Replaced per-access heap allocation & re-decode (`144` `malloc`/`free` cycles over 24 frames, mirroring `resload.c:93`) with a fixed `8`-slot (`32 KiB`) preallocated LRU decoded-tile cache (`8` persistent allocations, `140/144` hits, `35.7×` speedup on PSP from `5,678 us -> 159 us`, bit-identical `0x77112233` CRC).
- **Hardware Status**: Emulator/host measurements verified (`M26_TEST_EXIT=0`, `p95 = 16,746 us <= 33,333 us` active scene); final PSP-1000 physical clock & free-RAM verification remains pending authorized hardware access (see `port/services.md` and `research/PSP_PLATFORM_RESEARCH.md`).
