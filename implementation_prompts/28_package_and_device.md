# Google Hydrogen • M28 Package and device

Implement only this Shockolate PSP milestone after verifying M27. The initial source import was dirty, desktop build failed and PSP compiler was absent from PATH. Check live status. The C game loop uses indexed canvases, RES archives, UI queues and C++ libraries. Preserve simulation timing, saves and desktop behavior. PSP owns native pad input and GU presentation. Read PORTING_ARCHITECTURE.md, PORTING_RULES.md, the M28 milestone and relevant research plans.

## Safety preflight

Only the confirmed shockolate-psp project root is writable. Before every command identify its working directory, reads and possible writes. No outside reads or writes without explicit authorization, including any external original repository. Use only authorized existing host tools as immutable prerequisites. Keep source, requirements, dependencies, SDK and toolchain configuration, scripts, generated files, tests, private assets, documentation, logs, caches and temporary files inside this root. Never store them in parent, home, global or unrelated locations. No global installs or system configuration changes. If an external installation, emulator, transfer or other outside access is necessary, stop, document why and request explicit authorization first.

Run git rev-parse --show-toplevel, git status --short --branch, git branch --show-current, git log -3 --oneline and git remote -v. Compare with PROJECT_STATUS.md and handoff.txt. Stop before editing on ambiguous root, unexpected changes, conflicting user edits or wrong branch. Preserve all user work. Never reset, clean, force-push, rewrite history, delete branches, overwrite remote work or run destructive cleanup or broad file operations. Never stage game/, SDK files, build trees, credentials or private fixtures. Review hooks and possible external writes. At completion inventory new files, ignored outputs and caches and verify containment and scope.

## Implementation

Trace port/psp/CMakeLists.txt, README.md:34–59. Resolve bare siblings relative to the preceding source directory. List intended files, purpose, interfaces and callers before editing. Limit changes to port/package.cmake, port/device.md, port/psp/CMakeLists.txt and the PSP harness for registration, port/psp/targets.cmake for source selection, port/tests/M28.cmake and M28 fixtures, requirements and status records. Leave other paths, desktop defaults, assets and later milestones untouched. Resolve any required scope expansion before editing.

1. Build clean PBP staging tree with code and license allowlist, verify digest, test missing data message then private data.
2. Run platform boot and performance protocol on emulator and authorized devices.

Implement the entire slice with bounded inputs, explicit errors and cleanup on partial initialization. Document ownership and platform decisions. Test the risk of emulator hides device faults. No placeholder qualifies as complete.

## Build and verification

Run from root in a fresh shell after checking paths. Keep Git in the original authorized environment. Record output and exit codes in .port/logs/M28.*. The initial cache is an M01 output. Create this milestone's CMake test script to assert actual results and fail on missing required evidence.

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
cmake -P port/package.cmake
cmake -P port/tests/M28.cmake
git diff --check
```

Run clang-format --dry-run --Werror on each changed C/C++ file, check warnings and run applicable unit, integration and desktop regressions. Acceptance requires evidence that Three cold boots each, suspend, saves and full benchmark pass on target hardware, no commercial data shipped. For target tests boot the built EBOOT.PBP in confined PPSSPP, record settings and version, exercise these cases and compare logs and captures to host fixtures. Repeat device checks per research/PSP_PLATFORM_RESEARCH.md on authorized hardware. If unavailable give reproducible remaining steps and mark unverified. Stop on unmet prerequisites, failed gates, memory overflow or unresolved regression.

## Review and handoff

Inspect full diffs and new files, scope, desktop behavior, memory, timing and final containment. Update handoff.txt even if blocked with branch, verified HEAD, exact files, commands, evidence, failures and one next task. On success hand off to M29 Release record. Update PROJECT_STATUS.md and MILESTONE_PLAN.md. Stage only named reviewed files, run git diff --cached --check and git diff --cached. Commit one passing unit as “M28 Package and device”. Run git push origin HEAD only after confirming authorized GitHub remote, branch and fast-forward safety. Record implementation hash, branch, tests, issues and actual push result in a follow-up documentation record. If blocked give the reason and exact recovery action. Never mark failing work complete.
