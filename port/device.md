# Shockolate PSP — Package & Device Verification Protocol (M28)

## Clean Package Staging (`port/package.cmake`)

- Staging destination: `.port/package/PSP/GAME/SHOCKOLATE/`
- Explicit allowlist only:
  - `PSP/GAME/SHOCKOLATE/EBOOT.PBP`
  - `PSP/GAME/SHOCKOLATE/COPYING.txt`
  - `PSP/GAME/SHOCKOLATE/LICENSE`
  - `PSP/GAME/SHOCKOLATE/README.md`
  - `PSP/GAME/SHOCKOLATE/DATA/README_DATA.txt` (instructions only; **zero** commercial `.RES`, `.DAT`, `.XMI`, `.EXE` assets)
- Digests recorded in `.port/package/PACKAGE_SHA256.txt`, verified bit-for-bit against `.port/psp/EBOOT.PBP`.

## Emulator Verification (`PPSSPPHeadless v2.0.1`)

- **Settings & Environment**: Confined `.port/tmp/M28_*` memstick/config/cache under repo root (`TMPDIR`, `HOME`, `XDG_*` confined inside `.port/`), headless PSP-1000 default clocks (`PPSSPPHeadless v2.0.1`).
- **Missing Commercial Data Test**:
  - Booting clean packaged `.port/package/PSP/GAME/SHOCKOLATE/EBOOT.PBP` without `DATA/ARCHIVE.DAT` prints `DATA_CHECK: MISSING res/data/ARCHIVE.DAT - copy System Shock DATA/ files to PSP/GAME/SHOCKOLATE/DATA/`, safely skips commercial-asset suites, passes core hardware/GE/audio/input checks, and exits `0`.
- **Three Consecutive Cold Boots With Private Data**:
  - Mounting local `game/SSHOCK/DATA/{ARCHIVE.DAT,CURRSAVE.DAT}` alongside packaged `EBOOT.PBP` across 3 independent cold boots passes `DATA_CHECK: PRESENT`, suspend/resume lifecycle (`LIFECYCLE_TEST: PASS (0)`), persistence & fault recovery (`STORAGE_TEST: PASS (0)`), memory/frame benchmark (`METRICS_TEST: PASS (0)`), and all 7 campaign stages (`CAMP_TEST: PASS (0)`) with identical CRCs and `0` regressions.

## Risk Mitigation: Emulator Hides Device Faults

`PPSSPPHeadless` uses permissive host memory alignment, simplified D-cache coherency, and faster host JIT timing than real PSP-1000 333 MHz Allegrex / 32 MiB SDRAM / MS Pro Duo I/O. Therefore emulator success **cannot** certify hardware timing or cache coherence.

## Physical PSP Hardware Status & Remaining Protocol

- **Hardware Status**: **UNVERIFIED ON PHYSICAL HARDWARE** (no authorized PSP-1000/2000/3000 device attached to this Linux host).
- **Remaining Reproducible Physical Hardware Steps** (per `research/PSP_PLATFORM_RESEARCH.md`):
  1. Copy clean `.port/package/PSP/GAME/SHOCKOLATE` to `ms0:/PSP/GAME/SHOCKOLATE` on disposable FAT32 Memory Stick and place legal `ARCHIVE.DAT`, `CURRSAVE.DAT`, and `*.RES` files in `ms0:/PSP/GAME/SHOCKOLATE/DATA/`.
  2. Test missing-data boot first (empty `DATA/` -> confirm `DATA_CHECK: MISSING` on screen and clean HOME exit).
  3. Restore private `DATA/` and execute **3 cold boots** on PSP-1000 (32 MiB) & PSP-2000/3000: verify `sceKernelTotalFreeMemSize` / `sceKernelMaxFreeMemSize >= 2 MiB` headroom, suspend/resume power switch toggle during active audio + GE rendering, save/backup recovery (`STORAGE_TEST`), active scene `p95 <= 33.33 ms`, and `CAMP_TEST: PASS (0)`.
  4. Record actual hardware `p50`/`p95`/`worst` frame times and `GE_METRICS_TEST` in `port/benchmark.md` before lifting M22's dependent perf-signoff hold.
