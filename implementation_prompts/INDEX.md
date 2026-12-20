# Google Hydrogen order

After implementation authorization, run one file per gate in order. Each inherits earlier outputs and needs the local plans, without the master prompt.

* [M01 Desktop baseline](01_desktop_baseline.md) after planning review and implementation authorization.
* [M02 SDK smoke](02_sdk_smoke.md) after M01.
* [M03 Target structure and ABI](03_target_structure_and_abi.md) after M02.
* [M04 SDL2 compatibility](04_sdl2_compatibility.md) after M03.
* [M05 Lifecycle and clock](05_lifecycle_and_clock.md) after M04.
* [M06 Resource paths](06_resource_paths.md) after M05.
* [M07 Control classifier](07_control_classifier.md) after M06.
* [M08 Pad and pointer transport](08_pad_and_pointer_transport.md) after M07.
* [M09 GE display](09_ge_display.md) after M08.
* [M10 Indexed frame transport](10_indexed_frame_transport.md) after M09.
* [M11 Canvas and fonts](11_canvas_and_fonts.md) after M10.
* [M12 Bitmap resources](12_bitmap_resources.md) after M11.
* [M13 Object interpreter safety](13_object_interpreter_safety.md) after M12.
* [M14 World frame](14_world_frame.md) after M13.
* [M15 World loading](15_world_loading.md) after M14.
* [M16 Simulation clock and events](16_simulation_clock_and_events.md) after M15.
* [M17 AI and collision](17_ai_and_collision.md) after M16.
* [M18 Gameplay integration](18_gameplay_integration.md) after M17.
* [M19 Menus and inventory](19_menus_and_inventory.md) after M18.
* [M20 Mini-games and text](20_mini-games_and_text.md) after M19.
* [M21 Audio output and SFX](21_audio_output_and_sfx.md) after M20.
* [M22 Renderer profile decision](22_renderer_profile_decision.md) after M21.
* [M23 Speech and cutscenes](23_speech_and_cutscenes.md) after M22.
* [M24 Music sequencing](24_music_sequencing.md) after M23.
* [M25 Persistence and preferences](25_persistence_and_preferences.md) after M24.
* [M26 Memory and timing](26_memory_and_timing.md) after M25.
* [M27 Campaign regression](27_campaign_regression.md) after M26.
* [M28 Package and device](28_package_and_device.md) after M27.
* [M29 Release record](29_release_record.md) after M28.

## Full-game PSP fixes after M29

Use the local `port/psp_game` target for these two prompts. The M29 harness exercises a different executable. These describe the boot fixes already present in the local full game.

* [30 Diagnose the silent boot log and close leaked files](30_psp_game_boot_trace_and_leaks.md) starts from the 20 December device log.
* [31 Fix the menu-to-game resource load](31_psp_game_resource_loading.md) uses the measurements from 30 and verifies New Game and Continue.

## Native PSP GE world rendering • 60 FPS on PPSSPP and 40 FPS on PSP

Start at 32. Read the [device baseline, renderer contract and build instructions](PSP_PERFORMANCE.md) with each prompt. Keep the software path available throughout. These stages are planned work.

1. [32 Measure the frame budget](32_frame_time_attribution.md) and identify unmeasured CPU time.
2. [33 Overlap CPU and GE work](33_psp_presentation.md) with bounded frame ownership.
3. [34 Draw real world geometry on the GE](34_world_rendering.md) using the existing visibility pipeline.
4. [35 Cache textures and palettes](35_texture_cache.md) within the PSP memory budget.
5. [36 Draw sprites, models and lighting](36_objects_and_lighting.md) with correct visibility and blending.
6. [37 Composite the software HUD](37_hud_and_widescreen.md) and compare native 480×272 world rendering.
7. [38 Optimize remaining CPU costs](38_remaining_frame_cost.md) using the new measurements.
8. [39 Validate both FPS targets and frame pacing](39_hardware_validation.md) and test an optional evenly paced 30 FPS mode.
