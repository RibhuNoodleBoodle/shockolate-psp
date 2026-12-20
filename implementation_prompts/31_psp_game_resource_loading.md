# Google Hydrogen • 31 • Fix the menu-to-game resource load

Implement the full-game fix using [30](30_psp_game_boot_trace_and_leaks.md) and its test results. New Game and Continue must reach playable gameplay with valid assets. A failed load must identify the affected file, unwind partial work and leave saves intact. Preserve the original game data, simulation, native GE renderer and desktop behavior.

Read the project rules and check live Git status. Work in the existing local `port/psp_game` target and its source inputs. Keep fixtures, build directories and emulator writes inside the project. Preserve untracked source and private assets. Avoid changes to the M29 harness, existing builds and the mounted device.

## Trace the actual transition

Follow both `journey_newgame_func` and `load_that_thar_game` in `src/GameSrc/setup.c` through `init.c::object_data_load`. The first OBJART2/OBJART3 pair in `objsim.c::obj_set_secondary_properties` is temporary. The following `cybmem.c::load_dynamic_memory(DYNMEM_ALL)` opens TEXTURE, HANDART, then OBJART2 and OBJART3 again, retaining the archives. The intro is normally still live until `setup_exit`. New Game then needs source and destination handles for the initial game copy, followed by level and object art reads. A log ending at HANDART can hide a later failure.

## Repair resource and caller error paths

1. In `src/Libraries/RES/Source/resfile.c`, validate the exact 128-byte header read, signature, directory seek, six-byte directory header, data offset and available space for all ten-byte entries. Use checked arithmetic and aligned data extents. Keep the packed disk format and MIPS-safe accesses. In `ResReadDirEntries`, read `min(64, remaining)` **entries** with `fread(buffer, sizeof *buffer, count, fd)` and require the returned count. The original single 640-byte item can return zero on a valid final partial block. Return an error on genuine truncation. Prevent partial registration or unwind only this open's descriptors, stream and slot. Preserve existing negative error meanings and add the detailed stage to the trace.
2. In `refacc.c::ResReadRefTable` and `readRefTableEntries`, check seek, count, allocation and offset reads before using them. Bound the table by the resource size. Preserve valid absent optional postures. Distinguish I/O failure from an optional missing reference. Propagate required failures from `obj_set_secondary_properties` through `obj_init` and `object_data_load`.
3. In `cybmem.c`, check `texture_fnum` **before** `load_textures()`. Check each acquisition before proceeding. Track only newly acquired resources, unwind them in reverse order on failure and preserve any previously loaded mask. Leave no invalid handle marked live. In `init.c`, set `objdata_loaded` only after successful initialization. Handle the existing already-loaded `ERR_NOEFFECT` case separately from failure. Ensure partial object initialization can be retried safely.
4. In `setup.c`, `gamewrap.c` and affected `saveload.c` callers, stop on failure before creating a player, replacing current game data or switching modes. Check copy and archive-open results. Stage a copy in a sibling temporary file and preserve the previous working file if replacement fails. Keep save slots untouched on failure. `criterr.c::critical_error` calls `src/MacSrc/InitMac.c::CleanupAndExit`, whose body is empty. Use explicit error returns and a visible, responsive PSP failure path. Verify the game can retry or exit cleanly.

## Resolve the measured bottleneck

Use 30's live counts and first error. If leak cleanup suffices through the entire transition, keep the simpler implementation. If only the trace failed, verify gameplay with tracing enabled and disabled. If an archive read or another subsystem fails with ample handles, fix the recorded operation and add its reproducer. Avoid inferring a missing file from an absent trace line.

If handle pressure persists, bound simultaneous physical read handles while retaining logical RES registrations. First shorten unnecessary lifetimes where safe. If that is insufficient, implement a PSP-only, bounded cache for immutable read-only archives under `res/data/`. Choose a budget from measurements that leaves room for copying two files, audio, case lookup and logging. Test under the simulated cap independently of any hardware claim.

* Keep the logical slot and owned path valid until `ResCloseFile`. Evict only idle physical streams. Reopen case-insensitively and seek to the correct offset before reads. Pin active reads across nested `RDF_LOADONOPEN`, reference-table reads and LZW decompression. Handle reopen failure without stale data or an unbounded retry.
* Audit `res.c`, `resfile.c`, `resload.c` and `refacc.c` for direct `resFile[].fd` access. A parked stream must never be mistaken for a free slot by `ResFindFreeFilenum`, close or shutdown. Guard indices before table access. Eviction must preserve live resource IDs, locks and decoded data. Exclude editable files, saves and create paths. Avoid preloading entire archives or increasing `MAX_RESFILENUM` to address physical handle pressure.
* Keep PSP-specific changes scoped to the full-game build. Verify `port/psp_game/CMakeLists.txt` still applies the alignment and audio fixes when regenerating its shims.

## Verification and completion

Add repeatable regression tests under `port/tests/`. Use the clean Release build commands in 30 with a new `psp-game-31.XXXXXX` directory. Run applicable desktop regressions for shared code changes. Record exact commands, exits, binary hash, emulator configuration, peak handles and memory, and the first failed stage under `.port/logs/`.

| Test | Required evidence |
| --- | --- |
| Valid private data | OBJART2, OBJART3, TEXTURE and HANDART index 418, 314, 651 and 16 entries respectively on the inspected dataset. Verify the second object-art pair, level load and OBJART as well. Keep these counts in test expectations only. |
| Fault injection | Fail each archive open separately, truncate synthetic headers and final blocks, fail a reference-table allocation and simulate full handles during the copy. Require a specific diagnostic, no invalid close, no stale flags, preserved save bytes and a successful retry after restoring the fixture. |
| Constrained I/O | Replay 30's ten-handle model against the implementation with tracing on and off. Check repeated alternating archive reads against uncapped results. If a cache was added, force eviction, nested reads and reopen failures. |
| Full-game PPSSPP | In a private test installation, complete Journey → New Game → difficulty/name confirmation → gameplay. Verify a world frame presented successfully after entering GAME_LOOP and demonstrate movement. Save to a disposable slot, return to Journey, Continue and verify restored state. Repeat three cycles with stable handle counts and no unbounded memory growth. |
| Physical PSP | On separately authorized hardware, repeat cold boot, New Game and Continue with the same PBP hash. Capture the trace before relaunch because startup removes it. If unavailable, record **UNVERIFIED ON PHYSICAL HARDWARE**. |

Report which failure was reproduced, which fixes changed the outcome and what remains unverified. A successful build, M29 pass, SETUP_LOOP marker or longer boot log alone is insufficient.
