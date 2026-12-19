# Subsystem judgments

Inferences from the local snapshot. K means keep with minimal change, A adapt, F substantial refactor, R PSP rewrite, X absent or inapplicable. Confidence concerns proposed reuse, not successful execution. Paths start in src/GameSrc unless qualified with M for src/MacSrc or L for src/Libraries. Gate references inherit earlier dependencies. Detailed source anchors, seams, risks and pass conditions follow.

|Subsystem|Class and confidence|Evidence and work|Cost or unresolved issue|Acceptance gate|
|---|---|---|---|---|
|Loop and timing|A high|mainloop.c mainloop and tickcount.c SDL clock → elapsed ticks|Overflow and suspend gaps|M05 wrap and resume|
|Simulation|K medium|gameloop.c game_loop retains pause and updates|Frame coupling|M16 event replay|
|World|A medium|saveload.c load_current_map via RES|Peak map transition|M15 repeat loads|
|Objects and interactions|A medium|objsim.c obj_init, input.c use_object_in_3d route aim|Pointer widths, target accuracy|M15,18 ID and use trace|
|AI and routes|K medium|newai.c ai_run, pathfind.c request_pathfind retain ordering|Dense CPU load|M17 blocked path|
|Physics|F medium|physics.c callbacks and L/EDMS test FIXPP ABI|Signed arithmetic drift|M17 collision parity|
|Scripts and events|K medium|trigger.c comparator_check and schedule.c compare_tstamps retain quest logic|Timestamp expansion|M16 door trace|
|Inventory and menus|A medium|invent.c cursor stack → focused UI|Backing buffers and drag|M19 item transfer|
|Mini-games|A high|mfdgames.c handler needs stop and modifiers|False right click|M20 stop once|
|Input|R high|L/INPUT SDL queries → native polling|Lost edges|M07–08,18 traces|
|Graphics|R medium|M/OpenGL.cc and M/Shock.c → GU|CPU draw and transfer|M09–10,14,22 captures|
|Text|A medium|L/2D ctxmac.h indexed fonts|Small glyph clarity|M11 clipped glyphs|
|Textures|A medium|citres.c bitmap decode, L/RES locks|Transient duplicates|M12 CRC and eviction|
|Models|F medium|L/3D interp.c checked opcode reads|Alignment traps|M13 transform parity|
|SFX and speech|F medium|M/SDLSound.c mixer → bounded sink|Voice count and storage latency|M21,23 no dropouts|
|Music|F low|M/Xmi.c MyThread and ADLMIDI sequencing|Synth CPU and races|M24 transition timing|
|Movies|F medium|cutsloop.c stream + palette synchronization|Decode bursts|M23 skip and drift|
|Persistence|A medium|gamewrap.c decode_player via safe storage|Partial writes and edition|M25 round trip|
|Settings|A high|M/Prefs.c GetPrefsPathFilename redirect|Desktop-only options|M25 restart|
|Filesystem|A medium|M/Modding.c, L/RES caseless.c resolve local roots|Case collisions|M06 seek test|
|Memory|F low|cybmem.c, frsetup.c and RES track lifetimes|Largest free block|M26 repeated loads|
|Threads|A low|M/Xmi.c SDL mutex, worker lifecycle|Deadlock and stack|M04,24 joins|
|Diagnostics|A high|M/Shock.c log_set_level → bounded markers|Log stalls|M05 failed startup trace|
|Localization|A medium|gamestrn.c get_string and locale archives|Glyphs and large speech files|M11,23 alternate locale|
|Networking|X medium|No active socket path established in SOURCE_INDEX.tsv|Check final imports|M28 link audit|
|Build and deployment|R medium|Root CMake desktop selection → PSP target|Host contamination|M01–03,28–29 clean boot|

## Traceability

|Gate|Inspection anchors|Change boundary|Risk|Pass test|
|---|---|---|---|---|
|M01 Desktop baseline|CMakeLists.txt:24–184, src/Libraries/SND/Source/lgsndx.h:31|port/desktop.cmake, port/requirements.md|Missing mixer despite sound off|systemshock links offline twice, missing dependency gives actionable error, capture startup to setup with private data or record separate runtime block|
|M02 SDK smoke|REFERENCES.md B, CMakeLists.txt:443|port/psp/CMakeLists.txt, port/psp/main.c, port/sdk.lock|Host linker leakage|PPSSPP shows correct ID and exits cleanly three times, absent toolchain fails before host fallback|
|M03 Target structure and ABI|src/Libraries/CMakeLists.txt, CMakeLists.txt:12–49,185–208|port/psp/abi.cpp, port/psp/targets.cmake|Packed loads and C++ runtime size|Probe matches host fixed-width vectors, intentionally wrong width fails, hello still boots|
|M04 SDL2 compatibility|src/MacSrc/Shock.c:229, src/MacSrc/SDLSound.c:18|port/psp/sdl_probe.c, port/services.md|SDL video may claim GU|Each service has a measured result or an explicit disabled path, no SDL3 linkage, failed initialization unwinds|
|M05 Lifecycle and clock|src/MacSrc/Shock.c:145, src/GameSrc/mainloop.c:125, src/GameSrc/tickcount.c TickCount|port/platform.h, port/psp/lifecycle.c, port/psp/main.c|Long stalls corrupt simulation|Controlled clock matches 100/357 conversion including wrap test, failed start and suspend produce no stale delta or double cleanup|
|M06 Resource paths|src/MacSrc/Modding.c AddResourceFile, src/Libraries/RES/Source/caseless.c, resfile.c|port/paths.h, port/psp/paths.c|Storage semantics|Mixed-case file reads exactly, missing file, duplicate case and read-only save path report errors without touching originals|
|M07 Control classifier|src/GameSrc/movekeys.c parse_motion_key, src/MacSrc/Prefs.c:551–575|port/pad.h, port/pad.c|Duplicate actions|All gameplay mappings and boundary cases give identical action sequences at three dispatch rates, overflow cancels safely|
|M08 Pad and pointer transport|src/Libraries/INPUT/Source/sdl_events.c pump_events, mouse.c:655, src/Libraries/UI/Source/event.c uiPoll|port/psp/controller.c, port/pointer.c, port/pointer.h|Missed short taps|Device trace covers all corners, drift, held drag, disconnect and nested switch without gameplay leakage|
|M09 GE display|src/MacSrc/Shock.c SDLDraw, REFERENCES.md E/G|port/psp/ge.c, port/psp/ge.h|Cache or stride artifacts|1000 correct frames and resume, forced undersized list fails safely, nonvideo SDL coexistence checked|
|M10 Indexed frame transport|src/MacSrc/ShockBitmap.c SetupOffscreenBitmaps, src/MacSrc/Shock.c SetSDLPalette|port/frame.h, port/psp/present.c|Clipped edges or stale palette|Padded checkerboard, palette-only fade and index 255 fixtures match reference, invalid pitch rejected|
|M11 Canvas and fonts|src/GameSrc/screen.c:152, src/Libraries/2D/Source/ctxmac.h gr_set_font, src/GameSrc/gamestrn.c get_string|port/psp/canvas.c, port/psp/canvas.h|Canvas pitch and localization|Indexed CRC matches desktop including clipped strings, missing glyph fallback bounded and legible|
|M12 Bitmap resources|src/GameSrc/citres.c master_load_bitmap_from_res, src/Libraries/RES/Source/resload.c:93, lzw.c|port/psp/resources.c, port/resources.h|Decode spikes|Compare bytes and anchors with desktop, truncated stream and forced eviction cannot free pinned data|
|M13 Object interpreter safety|src/Libraries/3D/Source/interp.c g3_interpret_object, clip.c, matrix.c|port/model_read.h, src/Libraries/3D/Source/interp.c|Pointer casts corrupt model state|Host and target match polygon order and landmarks for aligned and odd-address fixtures, bad opcode rejected|
|M14 World frame|src/GameSrc/frmain.c fr_rend, frterr.c, rendtool.c:435, gamerend.c gamesys_draw_func, render.c render_run|port/psp/scene.c, port/psp/scene.h|Hidden GL dependencies|Reference room and overlap captures meet graphics criteria, camera allocation failure returns safely|
|M15 World loading|src/GameSrc/saveload.c load_current_map, archiveformat.c, gamewrap.c decode_player, objsim.c obj_init|port/psp/world.c, port/world.h|Archive layout|Real room landmarks and object counts match desktop twice, corrupt map rejected without leaks|
|M16 Simulation clock and events|src/GameSrc/gameloop.c game_loop, gamesys.c gamesys_run, schedule.c compare_tstamps, trigger.c comparator_check|port/psp/simulation.c, port/simulation.h|Event ordering|Timed switch and door sequence matches desktop, paused ticks and wrap do not duplicate events|
|M17 AI and collision|src/GameSrc/newai.c ai_run, pathfind.c request_pathfind, physics.c cit_collision_callback, src/Libraries/EDMS|port/psp/actors.cpp, port/actors.h|CPU spikes and arithmetic drift|Enemy reaches same waypoint, blocked route stays blocked, door collision and projectile damage agree within documented fixed units|
|M18 Gameplay integration|src/GameSrc/input.c input_chk and fire_player_weapon, movekeys.c process_motion_keys, mouselook.c mouse_look_physics, mainloop.c mainloop|port/psp/play.c, port/psp/main.c, src/GameSrc/mainloop.c|Input order changes|Movement, cyber look, jump, lean, stance, lantern, weapons, use, held attack and pause trace match action counts, invalid target harmless|
|M19 Menus and inventory|src/GameSrc/setup.c, invent.c push_inventory_cursors, newmfd.c, src/Libraries/UI/Source/event.c uiPoll|port/psp/menu.c, port/menu.h|Invisible focus|Open and close every mode, drag item and use keypad, no fire or movement on held transitions|
|M20 Mini-games and text|src/GameSrc/mfdgames.c mfd_games_handler:243–267 and 1439–1443, src/GameSrc/gamewrap.c saveload_string|src/GameSrc/mfdgames.c, port/psp/text.c, port/psp/minigame.c|Right-click conflicts|Play Pong, test modifier-dependent click and Circle stop once, accept/cancel full-length name and guard overflow|
|M21 Audio output and SFX|src/MacSrc/SDLSound.c snd_start_digital and snd_sample_play, src/GameSrc/sndcall.c|port/audio.h, port/psp/audio.c|Callback starvation|Impulse stereo and concurrent effects match timing, invalid handle harmless, device reopen succeeds|
|M22 Renderer profile decision|src/MacSrc/OpenGL.cc draw_vertex and opengl_bitmap, src/GameSrc/frpipe.c|port/psp/ge_metrics.c, port/renderer-decision.md|Premature optimization|Publish measurements and retain working fallback, reject incomplete traces. Block dependent performance signoff if new renderer work required|
|M23 Speech and cutscenes|src/GameSrc/cutsloop.c cutscene_audiostream, audiolog.c, src/MacSrc/SDLSound.c|port/psp/stream.c, port/stream.h|A/V drift|Intro and log complete with ≤1 frame drift, truncated input or skip releases buffers and restores palette|
|M24 Music sequencing|src/MacSrc/Xmi.c MyThread and ShutdownReadXMI, src/MusicSrc/MusicDevice.c, src/GameSrc/musicai.c|port/psp/music.c, port/music.h|Synth exceeds CPU|Theme transition and note times match trace within one audio block, failed bank and repeated shutdown safe|
|M25 Persistence and preferences|src/GameSrc/gamewrap.c save_game, saveload.c save_current_map, src/MacSrc/Prefs.c GetPrefsPathFilename|port/psp/storage.c, port/storage.h|Partial writes|Desktop↔PSP round trip inventory, quest, map and settings, legacy fixture loads, simulated full disk and interruption preserve previous save|
|M26 Memory and timing|src/GameSrc/cybmem.c:150, frsetup.c:449, src/Libraries/RES/Source/resload.c:93|port/psp/metrics.c, port/benchmark.md|Fragmentation|Meet all memory plan limits or document failing scene and stop for focused follow-up, injected OOM unwinds|
|M27 Campaign regression|src/GameSrc/mainloop.c citadel_loops, gamewrap.c closedown_game, src/GameSrc/cyber.c|port/campaign.md, port/tests/campaign.tsv|Late scripted dependencies|Complete campaign from new game with no blockers or unexplained state drift, corrupted slot rejected|
|M28 Package and device|port/psp/CMakeLists.txt, README.md:34–59|port/package.cmake, port/device.md|Emulator hides device faults|Three cold boots each, suspend, saves and full benchmark pass on target hardware, no commercial data shipped|
|M29 Release record|port/device.md, port/requirements.md, LICENSE, COPYING.txt|port/release.md, port/manifest.tsv|Unreproducible distribution|Independent rebuild and clean install match reviewed manifest, missing license or test blocks signoff|
