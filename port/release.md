# Shockolate PSP — Release Record & Verification Archive (M29)

- **Project / Version**: `shockolate_psp` `0.7.8-g` (`BUILD_ID: shockolate-psp-0.7.8-m29`)
- **Source Baseline**: `main` `dc3529780c4b14370695c4258f852b12d1424cab` (upstream source baseline with M01–M28 commits `6b490ad`..`a2486b4`)
- **Distribution Status**: Clean non-commercial package verified on `x86_64` host and `PPSSPPHeadless v2.0.1`; **UNVERIFIED ON PHYSICAL HARDWARE** (no physical PSP-1000/2000/3000 device connected during verification).

---

## 1. Pinned Inputs & Independent Clean Rebuild

Every toolchain, dependency, and staging configuration is pinned locally inside `.port/` and `port/`:

| Component | Pinned Version / Identity | Source / Lock Location |
|---|---|---|
| Host Build Tooling | `CMake 4.2.3`, `GCC/G++ 15.2.0`, `GNU ld 2.46`, `Git 2.53.0` | `port/requirements.md` |
| Host SDL2 | `2.32.10` (`ENABLE_SDL2=ON`, `ENABLE_OPENGL=OFF`, `ENABLE_FLUIDSYNTH=OFF`) | `port/desktop.cmake` |
| Pinned `SDL2_mixer` | `2.8.2` (`b208916aed9250fe434360e6c6a95f0697bb7b01`) | `.port/deps/SDL_mixer` (offline FetchContent) |
| PSP Toolchain (`PSPDEV`) | `pspdev v20261203` (`psp-gcc 15.2.0`, `binutils 2.44`, `pspsdk`) | `.port/sdk`, `port/sdk.lock` |
| Target Emulator | `PPSSPPHeadless v2.0.1` | `.port/ppsspp/app/bin/PPSSPPHeadless` |

### Reproducing the Clean Build from Zero Build Directories

```sh
set -e -o pipefail
mkdir -p .port/tmp .port/home .port/cache .port/logs
export TMPDIR="$PWD/.port/tmp" HOME="$PWD/.port/home" XDG_CACHE_HOME="$PWD/.port/cache"
export XDG_CONFIG_HOME="$HOME/config" XDG_DATA_HOME="$HOME/data"
export PSPDEV="$PWD/.port/sdk" PATH="$PWD/.port/sdk/bin:$PATH"

rm -rf .port/desktop .port/psp .port/package
cmake -S . -B .port/desktop -C port/desktop.cmake -DFETCHCONTENT_FULLY_DISCONNECTED=ON
cmake --build .port/desktop --target systemshock -j4

psp-cmake -S port/psp -B .port/psp -DCMAKE_BUILD_TYPE=Release
cmake --build .port/psp -j4
cmake -P port/package.cmake
cmake -P port/tests/M29.cmake
```

Two independent clean Release builds (`.port/psp/EBOOT.PBP` and `.port/tmp/m29_indep_psp/EBOOT.PBP`) and the staged package binary `.port/package/PSP/GAME/SHOCKOLATE/EBOOT.PBP` produce the identical SHA-256 digest `d14955ec1178ba50d64334e0cd0c7323c441b5ee2a68bd3e842d066e9c366c6f` (`1,385,388`-byte stripped ELF), mitigating unreproducible distribution risk. Link map `.port/psp/shockolate_psp.map` contains zero `libUI_LIB.a`, `libSDL2.a`, `libGL.a`, or `libpspvram.a` objects.

---

## 2. Manifest & License Verification

- Complete checksum manifest: [`port/manifest.tsv`](manifest.tsv) (tab-separated category, path, byte size, SHA-256, license/origin, notes) and `.port/package/PACKAGE_SHA256.txt`.
- Open-source licenses: `COPYING.txt` and `LICENSE` are byte-identical GNU General Public License Version 3 (29 June 2007) texts, copied verbatim into `.port/package/PSP/GAME/SHOCKOLATE/COPYING.txt` and `LICENSE`.
- Commercial-asset safeguard: `port/package.cmake` enforces a strict allowlist (`EBOOT.PBP`, `COPYING.txt`, `LICENSE`, `README.md`, `DATA/README_DATA.txt`) and aborts if any `.RES`, `.DAT`, `.XMI`, `.EXE`, `.BAT`, `.MDI`, `.DIG`, `ARCHIVE`, or `CURRSAVE` file enters `.port/package`.

---

## 3. Clean Setup & Installation (PSP Memory Stick / PPSSPP)

1. Copy `.port/package/PSP/GAME/SHOCKOLATE/` cleanly to `ms0:/PSP/GAME/SHOCKOLATE/` on FAT32 Memory Stick (or `<memstick>/PSP/GAME/SHOCKOLATE/` for PPSSPP).
2. Copy your legally owned System Shock `DATA/` files (`ARCHIVE.DAT`, `CURRSAVE.DAT`, `TEXTURE.RES`, `GAMEPAL.RES`, etc.) into `PSP/GAME/SHOCKOLATE/DATA/`.
3. Verify missing-data handling before first play if needed: launching without `DATA/ARCHIVE.DAT` logs `DATA_CHECK: MISSING res/data/ARCHIVE.DAT - copy System Shock DATA/ files to PSP/GAME/SHOCKOLATE/DATA/` and exits cleanly without crashing.
4. Keep at least `2 MiB` free Memory Stick capacity alongside `DATA/` for atomic save/backup staging (`.tmp` + `.bak`) and `prefs.txt`.

---

## 4. PSP Controls Reference (`port/pad.h`, `port/pad.c`, `port/pointer.h`, `port/psp/controller.c`)

Input is polled natively via `sceCtrlSetSamplingMode` / `sceCtrlPeekBufferPositive` and dispatched through context-aware debounce/chord filtering (`PORT_CTX_GAMEPLAY`, `PORT_CTX_UI`, `PORT_CTX_MINIGAME`, `PORT_CTX_CUTSCENE`, `PORT_CTX_SUSPEND`):

| PSP Input | Gameplay (`PORT_CTX_GAMEPLAY`) | UI / Inventory / Minigame (`PORT_CTX_UI` / `MINIGAME`) | Cutscene / Suspend |
|---|---|---|---|
| Analog Stick | Movement / look (`port/pointer.c`) | Cursor movement | Ignored during `PORT_CTX_SUSPEND` |
| `Cross (X)` | Jump (`PORT_ACT_JUMP`) | Left click / hold (`UI_LEFT_DOWN`/`UP`); hold `Triangle`+`Cross` for modified click | Release skips cutscene (`CUTSCENE_SKIP`) |
| `Circle (O)` | Tap: reject overlay; Hold + D-Pad Up/Down: raise/lower stance; Hold + D-Pad Left/Right: lean | Right click (`UI_RIGHT_DOWN`/`UP`); short tap: `UI_CIRCLE_TAP` / `MINIGAME_STOP` | Release skips cutscene (`CUTSCENE_SKIP`) |
| `Square ([])` | Fire / Attack hold (`ATTACK_DOWN`/`UP`) | Tap opens virtual keyboard overlay (`UI_KBD_OVERLAY`) | Ignored |
| `Triangle (/\)` | Use / Interact once (`USE_ONCE`) | Modifier key when held with `Cross` (`UI_MOD_LEFT`) | Ignored |
| `L` / `R` Triggers | Turn Left / Turn Right (pressing both cancels turn safely) | Page / inventory scroll (`SCROLL_UP` / `SCROLL_DOWN`) | Ignored |
| `D-Pad` (tap < 200 ms) | `Up`: Flashlight; `Down`: Mouselook toggle; `Left`/`Right`: Prev/Next weapon; diagonal/opposing D-pad cancels safely | Directional navigation / chord suppressed on opposing pairs | Ignored |
| `Select` | Open Inventory (`OPEN_INVENTORY`, enters `UI`) | Close Inventory (`CLOSE_INVENTORY`) | Ignored |
| `Start` | Main Menu (`MAIN_MENU`) | Main Menu (`MAIN_MENU`) | Ignored |

---

## 5. Save Backup & Atomic Recovery (`port/storage.h`, `port/psp/storage.c`)

- **Read/Write Separation (`PortPaths`)**: Commercial read-only assets stay in `DATA/`. User preferences (`prefs.txt`) and save archives (`CURRSAVE.DAT`, etc.) write exclusively to the writable root configured in `PortPaths`.
- **Save Formats**: Enhanced saves encode/decode via Shockolate `PlayerLayout_M64` (`64`-field layout covering inventory, questvars, questbits, and map CRC), while original CD/floppy `PlayerLayout_M32` saves (`CURRSAVE.DAT`) are decoded compatibly without breaking legacy layouts.
- **Crash-Safe Atomic Write (`port_storage_write_atomic`)**:
  1. Writes full payload to a temporary sibling (`<target>.tmp`), flushing and closing cleanly.
  2. Reopens `<target>.tmp`, verifies exact byte length and `CRC32` checksum (`port_frame_crc32`). Full-disk or interrupted writes unlink `<target>.tmp` and preserve the previous valid save untouched.
  3. Copies existing valid target to `<target>.bak` (`keep_backup=true`) before unlinking/renaming `<target>.tmp` onto `<target>` (FatFS-compatible unlink-before-rename).
- **Manual / Automatic Recovery (`port_storage_recover_backup`)**: If a save becomes truncated or corrupt on disk, `port_storage_recover_backup` validates and restores `<target>.bak` back into place. To back up manually from a Memory Stick, copy `CURRSAVE.DAT`, `CURRSAVE.DAT.bak`, and `prefs.txt` off `ms0:/PSP/GAME/SHOCKOLATE/` over USB before editing saves.

---

## 6. Known Limitations

1. **Physical PSP Hardware Unverified**: Real PSP-1000 (32 MiB) / PSP-2000 / PSP-3000 hardware has not been attached to this host. `PPSSPPHeadless v2.0.1` timing and permissive cache/alignment can hide D-cache coherency or SDRAM latency faults. See `port/device.md` for the mandatory 3-cold-boot hardware protocol before public hardware release.
2. **M22 `GE_BATCH` Optimization Held Pending Hardware Timing**: M22 established a `4.81x` speedup potential via batched `GE_GU_QUADS` vs immediate 512 KiB chunk passes, but per `port/renderer-decision.md`, M26/M28 baseline (`GE_BASE`) was kept until physical PSP-1000 hardware timing confirms vertex-buffer benefit vs eDRAM bandwidth.
3. **Host `clang-format` Unavailable**: `clang-format` is not installed in the host Linux environment, so C/C++ formatting consistency is enforced by inspection and strict `-Wall -Wextra -Werror` compilation of `port/psp` rather than `clang-format --dry-run`.
4. **Input Fidelity Without Physical Keyboard/Mouse**: Keyboard-heavy actions use chorded triggers and `PORT_ACT_UI_KBD_OVERLAY` rather than a full hardware keyboard.

---

## 7. Rollback Procedure

1. **Binary / Code Rollback**:
   - Inspect milestone commits via `git log --oneline -n 30`.
   - To roll back the working tree or a release branch safely without rewriting shared history, create a revert commit (`git revert <commit>`) or check out a previous verified milestone commit (e.g. `a2486b4` for M28 or `e3ccac7` for M27) into a recovery branch, delete `.port/psp` and `.port/package`, and re-run the clean rebuild commands in Section 1.
2. **Save Rollback on PSP / Emulator**:
   - If a save slot fails validation (`bad_slot`) or becomes corrupt, retain `<save>.bak` and invoke save backup recovery (`port_storage_recover_backup`), or overwrite `CURRSAVE.DAT` from your Memory Stick USB backup copy of `CURRSAVE.DAT.bak`.

---

## 8. Milestone Evidence Linked by Commit & Device

| Milestone | Commit | Device Coverage (`x86_64` Host / `PPSSPPHeadless v2.0.1` / Physical PSP) | Primary Evidence / Gate |
|---|---|---|---|
| Baseline & M01–M05 | `c86f0f0`..`d66acbb` | Host + PPSSPP (`v2.0.1`); Hardware: UNVERIFIED | `port/requirements.md`, `port/sdk.lock`, `port/services.md`, `port/platform.h` (`M05.cmake=0`) |
| M06–M12 (Paths, Pad, GE, Canvas, RES) | `2355241`..`acbdd83` | Host + PPSSPP (`v2.0.1`); Hardware: UNVERIFIED | Zero `libGL.a`/`libSDL2.a`/`libUI_LIB.a` in `shockolate_psp.map`; native `sceGu`/`sceCtrl` (`M12.cmake=0`) |
| M13–M18 (Objects, World, Sim, Actors, Play) | `8b1006c`..`e20b4cb` | Host + PPSSPP (`v2.0.1`); Hardware: UNVERIFIED | CitL1 `ARCHIVE.DAT` render & gameplay state parity (`M18.cmake=0`) |
| M19–M21 (Menus, Minigames, Text, Audio) | `65a61a9`..`bfdfb1a` | Host + PPSSPP (`v2.0.1`); Hardware: UNVERIFIED | `libpspaudio` single-sink SFX/speech mix (`M21.cmake=0`) |
| M22–M24 (Renderer Decision, Stream, Music) | `fcb9109`..`f878a82` | Host + PPSSPP (`v2.0.1`); Hardware: UNVERIFIED | `port/renderer-decision.md`, `ADLMIDI` streaming (`M24.cmake=0`) |
| M25–M26 (Storage & Memory/Timing) | `8775bed`, `c937dd8` | Host + PPSSPP (`v2.0.1`); Hardware: UNVERIFIED | `4.53 MiB` static+BSS, `1,360 KiB` eDRAM, `scene_p95=16,746 us <= 33,333 us` (`M26.cmake=0`) |
| M27 (Campaign Regression) | `e3ccac7` | Host + PPSSPP (`v2.0.1`); Hardware: UNVERIFIED | 7-stage trace `L1..L10`, corrupt slot `-5`, Endgame parity (`M27.cmake=0`) |
| M28 (Package & Device) | `a2486b4` | Host + PPSSPP (`v2.0.1`); Hardware: **UNVERIFIED** | `port/device.md`, `port/package.cmake`, 0 commercial assets, missing-data + 3 cold boots (`M28.cmake=0`) |
| M29 (Release Record) | Current (`HEAD` + clean rebuild) | Host + PPSSPP (`v2.0.1`); Hardware: **UNVERIFIED** | `port/release.md`, `port/manifest.tsv`, bit-for-bit clean rebuild + license match (`M29.cmake=0`) |
