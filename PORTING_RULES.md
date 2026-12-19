# Project safety

Only the confirmed shockolate-psp project root is writable. Before every command identify its working directory, reads and possible writes. No outside reads or writes without explicit authorization, including any external original repository. Use only authorized existing host tools as immutable prerequisites. Keep source, requirements, dependencies, SDK and toolchain configuration, scripts, generated files, tests, private assets, documentation, logs, caches and temporary files inside this root. Never store them in parent, home, global or unrelated locations. No global installs or system configuration changes. If an external installation, emulator, transfer or other outside access is necessary, stop, document why and request explicit authorization first.

Run git rev-parse --show-toplevel, git status --short --branch, git branch --show-current, git log -3 --oneline and git remote -v. Compare with PROJECT_STATUS.md and handoff.txt. Stop before editing on ambiguous root, unexpected changes, conflicting user edits or wrong branch. Preserve all user work. Never reset, clean, force-push, rewrite history, delete branches, overwrite remote work or run destructive cleanup or broad file operations. Never stage game/, SDK files, build trees, credentials or private fixtures. Review hooks and possible external writes. At completion inventory new files, ignored outputs and caches and verify containment and scope.

Use separate build shells with reviewed tools and confined paths. Suggested setup from root

```sh
mkdir -p .port/tmp .port/home .port/cache .port/logs
export TMPDIR="$PWD/.port/tmp" HOME="$PWD/.port/home" XDG_CACHE_HOME="$PWD/.port/cache"
export XDG_CONFIG_HOME="$HOME/config" XDG_DATA_HOME="$HOME/data"
export PSPDEV="$PWD/.port/sdk" PATH="$PWD/.port/sdk/bin:$PATH"
```

Inspect tools for additional caches and network access. Use private local fixtures only. At each smallest unit update handoff.txt, status and milestone evidence even on failure. Review complete diff, test logs, desktop behavior and performance. Commit only explicitly staged passing scope. Verify branch, origin and remote history, push authorized passing major checkpoints only by fast-forward. Record implementation hash and actual push outcome in a subsequent status entry. Stop and record recovery if blocked. An intentionally broken intermediate checkpoint needs prior approval.
