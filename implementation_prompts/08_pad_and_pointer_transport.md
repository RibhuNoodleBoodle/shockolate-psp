# Google Hydrogen • M08 Pad and pointer transport

Implement only this Shockolate PSP milestone after verifying M07. The initial source import was dirty, desktop build failed and PSP compiler was absent from PATH. Check live status. The C game loop uses indexed canvases, RES archives, UI queues and C++ libraries. Preserve simulation timing, saves and desktop behavior. PSP owns native pad input and GU presentation. Read PORTING_ARCHITECTURE.md, PORTING_RULES.md, the M08 milestone and relevant research plans.

## Safety preflight

Only the confirmed shockolate-psp project root is writable. Before every command identify its working directory, reads and possible writes. No outside reads or writes without explicit authorization, including any external original repository. Use only authorized existing host tools as immutable prerequisites. Keep source, requirements, dependencies, SDK and toolchain configuration, scripts, generated files, tests, private assets, documentation, logs, caches and temporary files inside this root. Never store them in parent, home, global or unrelated locations. No global installs or system configuration changes. If an external installation, emulator, transfer or other outside access is necessary, stop, document why and request explicit authorization first.

Run git rev-parse --show-toplevel, git status --short --branch, git branch --show-current, git log -3 --oneline and git remote -v. Compare with PROJECT_STATUS.md and handoff.txt. Stop before editing on ambiguous root, unexpected changes, conflicting user edits or wrong branch. Preserve all user work. Never reset, clean, force-push, rewrite history, delete branches, overwrite remote work or run destructive cleanup or broad file operations. Never stage game/, SDK files, build trees, credentials or private fixtures. Review hooks and possible external writes. At completion inventory new files, ignored outputs and caches and verify containment and scope.

## Implementation

Trace src/Libraries/INPUT/Source/sdl_events.c pump_events, mouse.c:655, src/Libraries/UI/Source/event.c uiPoll. Resolve bare siblings relative to the preceding source directory. List intended files, purpose, interfaces and callers before editing. Limit changes to port/psp/controller.c, port/pointer.c, port/pointer.h, port/psp/CMakeLists.txt and the PSP harness for registration, port/psp/targets.cmake for source selection, port/tests/M08.cmake and M08 fixtures, requirements and status records. Leave other paths, desktop defaults, assets and later milestones untouched. Resolve any required scope expansion before editing.

1. Read native samples into bounded queue, apply classifier once per generation.
2. Produce logical mouse motion, button pairs and capture using shared viewport.
3. Instrument sample loss with mock UI sink.

Implement the entire slice with bounded inputs, explicit errors and cleanup on partial initialization. Document ownership and platform decisions. Test the risk of missed short taps. No placeholder qualifies as complete.

## Build and verification

Run from root in a fresh shell after checking paths. Keep Git in the original authorized environment. Record output and exit codes in .port/logs/M08.*. The initial cache is an M01 output. Create this milestone's CMake test script to assert actual results and fail on missing required evidence.

```sh
set -e
mkdir -p .port/tmp .port/home .port/cache .port/logs
export TMPDIR="$PWD/.port/tmp" HOME="$PWD/.port/home" XDG_CACHE_HOME="$PWD/.port/cache"
export XDG_CONFIG_HOME="$HOME/config" XDG_DATA_HOME="$HOME/data"
export PSPDEV="$PWD/.port/sdk" PATH="$PWD/.port/sdk/bin:$PATH"
cmake -S . -B .port/desktop -C port/desktop.cmake -DFETCHCONTENT_FULLY_DISCONNECTED=ON
cmake --build .port/desktop --target systemshock -j4
psp-gcc -v
psp-cmake -S port/psp -B .port/psp -DCMAKE_BUILD_TYPE=Release
cmake --build .port/psp -j4
cmake -P port/tests/M08.cmake
git diff --check
```

Run clang-format --dry-run --Werror on each changed C/C++ file, check warnings and run applicable unit, integration and desktop regressions. Acceptance requires evidence that Device trace covers all corners, drift, held drag, disconnect and nested switch without gameplay leakage. For target tests boot the built EBOOT.PBP in confined PPSSPP, record settings and version, exercise these cases and compare logs and captures to host fixtures. Repeat device checks per research/PSP_PLATFORM_RESEARCH.md on authorized hardware. If unavailable give reproducible remaining steps and mark unverified. Stop on unmet prerequisites, failed gates, memory overflow or unresolved regression.

## Review and handoff

Inspect full diffs and new files, scope, desktop behavior, memory, timing and final containment. Update handoff.txt even if blocked with branch, verified HEAD, exact files, commands, evidence, failures and one next task. On success hand off to M09 GE display. Update PROJECT_STATUS.md and MILESTONE_PLAN.md. Stage only named reviewed files, run git diff --cached --check and git diff --cached. Commit one passing unit as “M08 Pad and pointer transport”. Run git push origin HEAD only after confirming authorized GitHub remote, branch and fast-forward safety. Record implementation hash, branch, tests, issues and actual push result in a follow-up documentation record. If blocked give the reason and exact recovery action. Never mark failing work complete.
