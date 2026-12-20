# Shockolate PSP

Play the original **System Shock** on a PlayStation Portable using the Shockolate engine. The PSP port presents the game's indexed software renderer through the PSP Graphics Engine and maps the analog nub and buttons to movement, aiming and mouse input.

**Experimental hardware build.** A New Game test reaches gameplay in PPSSPP. On a physical PSP, the previous build crashed while restoring objects on the first level. The current build fixes an unaligned memory access in that code. Hardware confirmation is pending. Back up your saves before testing.

## Install on a PSP

You need a PSP that can run homebrew, a built `EBOOT.PBP`, and your own copy of the original CD-ROM game data. The repository contains source code only. The floppy edition uses an older data format.

1. Create `PSP/GAME/SHOCKOLATE/` on the Memory Stick and put `EBOOT.PBP` there.
2. Create `res/data/` inside that folder. Copy the **contents** of the game's `SSHOCK/DATA/` into it. Check that `ARCHIVE.DAT` sits directly inside `res/data/`.
3. Copy `SSHOCK/SOUND/` to `res/sound/` and `SSHOCK/GEN/` to `res/gen/`. Keep their subdirectories intact.
4. Safely eject the card. Open **Game → Memory Stick → System Shock PSP** and choose **New Game**.

```text
PSP/GAME/SHOCKOLATE/
├── EBOOT.PBP
└── res/
    ├── data/
    │   ├── ARCHIVE.DAT
    │   ├── OBJPROP.DAT
    │   ├── TEXTURE.RES
    │   └── …remaining DATA files
    ├── gen/
    └── sound/
        └── sblaster/
```

For an update, replace only `EBOOT.PBP`. Keep the directory writable for saves, preferences and the boot log.

## Display

The PSP renders a 320×200 canvas and stretches it to fill the 480×272 screen. The 3D view keeps the original vertical framing and widens the horizontal field of view from 80° to about 96°. The HUD and pointer use the original canvas coordinates. Saved desktop resolution and half-resolution settings are ignored on PSP.

### Performance measurements

The top-left counter shows gameplay frames presented per second, refreshed every half second. Pausing or leaving gameplay resets the sample. After playing for at least five seconds, look for `perf` lines in `psp_boot.log` before restarting.

Each line summarizes a sampling window. `frames` counts successful presentations and `draws` counts frames that ran the world renderer. Times are in microseconds (1,000 µs = 1 ms). `avg`, `p95` and `max` describe frame intervals. The remaining fields give average time per frame spent rendering, simulating physics, submitting the display list, waiting for the GE and swapping buffers (including VSync). Other game logic and I/O also contribute to frame time.

## Controls

Press **Select** to switch between the pointer-driven HUD and fullscreen play. If the nub moves a cursor when you want to walk, switch to fullscreen. If it turns your view, press **D-pad Down** to switch back to movement. This levels the camera while keeping your facing direction.

| Button | Menus and HUD | Fullscreen play |
| --- | --- | --- |
| Analog nub | Move pointer | Move and strafe, or aim with mouselook |
| Cross | Left click | Jump |
| Circle | Right click | Escape on release, or hold for posture and lean |
| Square | Keyboard overlay in supported menus | Attack |
| Triangle | Modify a Cross click | Use |
| L / R | Scroll | Turn left / right |
| Select | Confirm in setup or enter fullscreen from HUD | Return to HUD |
| Start | Escape | Escape |

In fullscreen, tap **D-pad Left / Right** to cycle weapons or **Up** for the flashlight. Hold **Circle** and press **Up / Down** to change posture or **Left / Right** to lean.

## Build the full game

Use a PSPDEV toolchain with PSPSDK, `psp-cmake`, CMake 3.28 or newer and Ninja. Set `PSPDEV` to your toolchain's installation directory. Run these commands from the repository root.

```sh
export PATH="$PSPDEV/bin:$PATH"
psp-cmake -S port/psp_game -B build/psp-game -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/psp-game --target shockolate_psp_game -j4
```

Install **`build/psp-game/EBOOT.PBP`**. Optional local XMB artwork goes in `port/psp_game/ICON0.PNG` and `port/psp_game/PIC1.PNG` before configuration.

The [full game](port/psp_game/) and the [milestone test harness](port/psp/) are separate builds. The older [release record](port/release.md) and its `DATA/` layout apply to the harness. For desktop builds, see [desktop notes](DESKTOP.md) and [compilation instructions](COMPILING.md).

## Troubleshooting and testing

- **Missing archive message** — Check for an extra `DATA/` directory inside `res/data/`.
- **Crash or freeze** — Copy `PSP/GAME/SHOCKOLATE/psp_boot.log` **before launching again**. Startup replaces this file. Report the PSP model, firmware, build commit, last action and final 20 log lines. Leave game files and saves out of public reports.
- **Hardware smoke test** — Start a new game, move in the first room, switch between HUD and fullscreen, then save to an unused slot and try Continue. Record where the test stopped.

For the [automated PPSSPP test](port/tests/psp_game_boot.py), configure a separate build with `-DPSP_TEST_NEW_GAME=ON`. This setting starts a new game automatically. Use it only with disposable test data. The test expects PPSSPPHeadless at `.port/ppsspp/app/bin/PPSSPPHeadless` and a private copy of the installed `res/` tree under `.port/tmp/ppsspp_full_game/memstick/PSP/GAME/SHOCKOLATE/`.

```sh
mkdir -p .port/logs .port/tmp .port/home .port/cache
psp-cmake -S port/psp_game -B build/psp-test -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSP_TEST_NEW_GAME=ON
cmake --build build/psp-test -j4
python3 port/tests/psp_game_boot.py build/psp-test/EBOOT.PBP
```

The test checks the first gameplay frame and runs four cases with deliberately truncated copies of resource archives.

## Credits and license

Based on [Shockolate](https://github.com/Interrupt/systemshock) and the PowerPC source released by Night Dive Studios. See the [GNU GPL v3 license](LICENSE) and individual source notices. Original System Shock game data must be supplied separately.
