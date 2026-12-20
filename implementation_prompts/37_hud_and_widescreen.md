# Google Hydrogen • 37 • Composite the software HUD and test native resolution

**PPSSPP targets 60 FPS (16.67 ms). Physical PSP targets 40 FPS (25.00 ms).** Measure each independently.

Integrate the GE world into the interactive full game under [the shared contract](PSP_PERFORMANCE.md). Trace `src/GameSrc/frsetup.c::fr_send_view`, `FrUtils.c`, `fullscrn.c`, `port/psp_game/psp_bitmap.c`, `psp_events.c`, `psp_present.c`, `profile.c` and `psp_shock.c::SDLDraw`.

1. Retain the indexed 320×200 HUD, menus, MFDs, weapons, cursor and text. Isolate the 3D window with explicit coverage or a mask so opaque HUD black, palette changes and transparent regions all work. Composite once in the owning GE list. Keep the FPS counter last. Eliminate redundant software world copies only when the GE path owns that view.
2. Preserve the HUD's 268×108 world subview at its actual logical origin and the 320×200 fullscreen view. Map rectangle edges consistently to 480×272, including scissor bounds and inverse pointer mapping. Use the same projection for picking and drawing. Verify the center reticle and corner clicks. Keep the movement-mode camera reset.
3. Compare two GE paths behind a setting. First render at 320×200 and stretch to the panel. Then render directly into the corresponding native 480×272 world viewport, retaining the logical HUD. Preserve approximately 96° horizontal FOV, 64.4° fullscreen vertical and 44.2° HUD vertical. Derive aspect from the physical viewport once. Avoid applying the existing software widescreen correction twice.
4. Keep menus, automap, cutscenes and unsupported effects on a complete software path. Drain safely across transitions. Preserve saves, the existing default display preferences and desktop behavior. Expose the selected renderer, actual world resolution, logical UI size and fallback reason in diagnostic output.

## Acceptance

Extend `port/tests/psp_game_boot.py` so each backend checks its actual viewport and projection. Keep existing software assertions. Test HUD → fullscreen → HUD, aiming, inventory drag, palette fades, subtitles and menu return. Compare native and scaled modes on the same route on each platform, reporting frame distributions, image quality, VRAM and input response. Keep native resolution optional unless hardware measurements show it meets the target with correct output.
