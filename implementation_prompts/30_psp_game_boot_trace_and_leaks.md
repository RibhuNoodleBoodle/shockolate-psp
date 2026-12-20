# Google Hydrogen • 30 • Diagnose the silent boot log and close leaked files

Implement this in the full game under `port/psp_game`. Make resource loading observable when the logger itself cannot open a file. Fix the confirmed leaks, then measure the remaining peak open files through the transition from Journey to gameplay. Leave any change to archive caching for [31](31_psp_game_resource_loading.md).

## Evidence from 20 December 2026

The supplied `PSP/GAME/SHOCKOLATE/psp_boot.log` has 72 lines. The deployed EBOOT matched `.port/psp_game/EBOOT.PBP` byte for byte by SHA-256 (`d589763d2cb11bbdb05260b16e3f47b8e632fd22e0310c0b0069443583bf7e79`). The `port/psp` milestone harness and its M29 test have a different entry point.

| Lines | Observed result |
| --- | --- |
| 1–62 | Initialization, splash call, Journey draw, tune call and SETUP_LOOP entry all return. |
| 63–66 | OBJART2 starts at slot 8 and finishes indexing 418 entries. |
| 67 | OBJART3 starts at slot 9. No directory markers follow for it. |
| 68–71 | TEXTURE reuses slot 8 and finishes indexing 651 entries. |
| 72 | HANDART starts at slot 9. The log ends without an assertion, critical error or open result. |

All four deployed files matched `game/SSHOCK/DATA/` byte for byte. Their signatures and directory extents checked out. OBJART3 has 314 entries and HANDART has 16. The log alone cannot identify the failing call or distinguish New Game from Continue.

`fn` is a RES table index from `ResFindFreeFilenum()`, with slots 1 through 31. In `port/psp_game/CMakeLists.txt`, the generated `ro: start` comes before `fopen_caseless`, and `ro: seek_dir` comes after header validation. In `psp_shock.c`, every `psp_boot_trace()` opens, appends and closes the log, silently dropping output on open failure. In `src/GameSrc/objsim.c`, failure to open the second art archive currently leaks the first. Reuse of slot 8 suggests the pair actually closed normally. Investigate lost log writes first.

## Reproduce before changing behavior

Read `PORTING_RULES.md`, `PROJECT_STATUS.md` and `handoff.txt`. Check the live Git root, branch and status. Preserve the existing local full-game sources, private data, saves and build outputs. Keep tests and writes inside the project. Use a fresh emulator memory stick under `.port/tmp`. Never run tests against the mounted PSP or copy anything to it. Edit source inputs and CMake, never generated files in `.port`. Preserve native GE rendering and desktop behavior.

Write a deterministic test with a shared open-file budget for the test logger and game. Model seven persistent RES files, one leaked IPAL stream and an illustrative cap of ten. Each original log append temporarily needs another handle. Open OBJART2 and OBJART3, close both, then keep TEXTURE and HANDART open and attempt the next OBJART2. This model reproduces lines 63–72 even when both slot-9 opens succeed. Treat ten as a test parameter. Measure actual limits separately. Include an uncapped run and a run where the second archive really fails.

## Implement

1. In `port/psp_game/psp_shock.c`, retain a bounded in-memory trace with sequence numbers, a dropped-record count and the first failure preserved. Check open, partial write and close results. Retry buffered records when handles are released and at safe transition and shutdown points. Keep a visible fallback for fatal failures when the log is unwritable. Preserve caller errno. Avoid recursion, per-frame file writes and a permanent extra handle. Keep crash-sensitive checkpoints promptly flushed when possible.
2. Instrument the real PSP RES path in `src/Libraries/RES/Source/{resfile,caseless}.c` and the PSP build wiring. Record operation, relative filename, RES slot, mode, return value, live and peak counts, and failure stage. Track non-RES opens for IPAL, archive copy, audio and the logger separately. Capture the first failed fopen errno before case fallback can overwrite it. Capture final errno and native PSP return codes where available. Preserve case-insensitive lookups. Distinguish no free slot, open failure, short header, bad signature, seek/read failure and success. Pair every start with a result and each successful open with eventual close or recorded live ownership.
3. In `src/GameSrc/init.c::shock_alloc_ipal`, check the 32,768-byte read and close `temp` on every path after open. Report a short read before using partial palette data. In `objsim.c::obj_set_secondary_properties`, stop after a failed first open and close every acquired archive on every exit. In `gamewrap.c::copy_file`, close the source if the destination fails to open and propagate copy and close failures. Preserve the original error across cleanup.
4. Mark the selected Journey action, `object_data_load`, secondary properties, dynamic loads, archive copy, level load, mode switch and first successfully presented gameplay frame. Log an attempted frame separately from confirmed presentation. Check the generated PSP sources after reconfigure. Replace or guard stale CMake string replacements so missing instrumentation fails visibly.

## Build and handoff

Run from the project root with the existing local SDK. Use a fresh build directory and retain the original PBP for comparison.

```sh
set -eu
mkdir -p .port/tmp .port/home .port/cache .port/logs
export TMPDIR="$PWD/.port/tmp" HOME="$PWD/.port/home" XDG_CACHE_HOME="$PWD/.port/cache"
export XDG_CONFIG_HOME="$HOME/config" XDG_DATA_HOME="$HOME/data"
export PSPDEV="$PWD/.port/sdk" PATH="$PWD/.port/sdk/bin:$PATH"
build=$(mktemp -d "$TMPDIR/psp-game-30.XXXXXX")
psp-cmake -S port/psp_game -B "$build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --target shockolate_psp_game -j4
sha256sum "$build/EBOOT.PBP"
git diff --check
```

Run the tests against the changed code. Force log-open failure during successful resource I/O and verify ordered recovery after close. Force each partial-open failure, short IPAL and destination-open failure. Check counts return to baseline. Exercise Journey in confined PPSSPP with private data at `res/data/`. The existing emulator log stops at SETUP_LOOP and supplies no gameplay evidence.

Save commands, PBP hash, test exits, peak counts, first failing operation and remaining unknowns under `.port/logs/`. Hand off the measured results to 31 even if the device is unavailable. Label simulated, emulator and physical results separately. Do not claim a hardware limit or a successful game start from a menu-only run.
