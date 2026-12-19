# Ordered gates

M01–15 passed; M16–29 pending. Each section is one independently reviewed commit and authorized push checkpoint with its title and ID. Require the previous passing gate. Preserve unrelated files and desktop behavior. Paths in the deliverable sentence are proposed changes. Source citations are inspection anchors. Each step also owns port/tests/ID.cmake and scoped fixtures, status, requirements and handoff. Register target files in port/psp/CMakeLists.txt and targets.cmake as available. Use the matching numbered prompt for commands. If blocked, keep last working target selectable, isolate changes and document failure. Roll back a published regression only with a separately reviewed corrective commit. Never discard work. Record hash, branch, test logs, push result, open issues and one next action after every gate.

First establish a desktop oracle because source is mostly untracked. Probe services before binding them. Prove native presentation and synthetic fixtures before loading levels to isolate hardware failures. Defer geometry decisions until gameplay produces a representative load. Test media after silent gameplay to separate compute and audio contention. Recheck budgets with all services before campaign and device signoff.

## M01 Desktop baseline (PASSED)

After planning review, inspect CMakeLists.txt:24–184, src/Libraries/SND/Source/lgsndx.h:31. Deliver port/desktop.cmake, port/requirements.md.

Inventory SDL and mixer headers and imported targets. Pin a compatible local mixer and transitive requirements, set paths in a CMake initial cache, enable sound and disable optional synth and GL. Record the source digest and build system versions.

Verified 2026-12-19 — `port/desktop.cmake`, `port/requirements.md`, and `port/tests/M01.cmake` passed: `systemshock` linked offline twice via pinned `.port/deps/SDL_mixer` (`2.8.2`, `b208916`), missing dependency reports actionable `SDL2_mixer` error, `ENABLE_SOUND=OFF` reproduces `SDL_mixer.h` failure at `lgsndx.h:31`, and headless startup with private `game/app/SSHOCK/DATA` reached `SETUP_LOOP` (`Showing main menu, starting game loop`). Handed off to M02 SDK smoke.

## M02 SDK smoke (PASSED)

After M01, inspect REFERENCES.md B, CMakeLists.txt:443. Deliver port/psp/CMakeLists.txt, port/psp/main.c, port/sdk.lock.

Verify local SDK identity and cross tools. Build a separate C hello target with module metadata, exit callback and create_pbp_file. Print build ID, check link map and PBP.

Verified 2026-12-19 — `port/sdk.lock`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M02.cmake` passed: `psp-gcc` 15.2.0 (`pspdev` `v20261203`) built ELF32 MIPS `shockolate_psp` and `EBOOT.PBP` with zero `psp-fixup-imports` warnings and zero host linker paths in `shockolate_psp.map`; missing-toolchain configure fails before host fallback; confined `PPSSPPHeadless` (`v2.0.1`) printed `BUILD_ID: shockolate-psp-0.7.8-m02` and exited `0` across 3/3 runs. Hardware PSP verification remains pending device access. Handed off to M03 Target structure and ABI.

## M03 Target structure and ABI (PASSED)

After M02, inspect src/Libraries/CMakeLists.txt, CMakeLists.txt:12–49,185–208. Deliver port/psp/abi.cpp, port/psp/targets.cmake.

Split PSP source manifest from desktop, wire C and C++ link probe with generated version header. Assert signed char, integer widths, alignment, byte order and fixed arithmetic, emit ELF map.

Verified 2026-12-19 — `port/psp/targets.cmake`, `port/psp/abi.cpp`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M03.cmake` passed: split PSP targets (`shockolate_psp_lg`, `shockolate_psp_fix`) built with `-fno-exceptions -fno-rtti` (ELF size 179,368 bytes, clean map), PSP `EBOOT.PBP` output in `PPSSPPHeadless` (`v2.0.1`) matched host `abi.cpp` + `FIX` vectors byte-for-byte (signed char, widths, alignment, little-endian, odd-offset packed reads, `fix_mul`/`fix_div`/`fix_mul_div`/`fix_sqrt`/`fix_sin`/`fix_cos`), and `-DSHOCKOLATE_ABI_TEST_WRONG_WIDTH` failed `static_assert` compilation. Hardware PSP verification remains pending device access. Handed off to M04 SDL2 compatibility.

## M04 SDL2 compatibility (PASSED)

After M03, inspect src/MacSrc/Shock.c:229, src/MacSrc/SDLSound.c:18. Deliver port/psp/sdl_probe.c, port/services.md.

Build isolated SDL2 probe using platform research table. Separate video from nonvideo tests, record exact version, drivers and errors. Choose per-service native fallback and verify a clean return to hello.

Verified 2026-12-19 — `port/psp/sdl_probe.c`, `port/services.md`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M04.cmake` passed: PSPDEV SDL2 `2.32.10` (zero SDL3 linkage in maps) measured in `PPSSPPHeadless` `v2.0.1`; non-video `EBOOT.PBP` passed timer, joystick (`PSP builtin joypad`), audio (`psp` 48kHz 2ch), 8-bit indexed surface/palette, thread/mutex, invalid-driver failure unwind (`was_init=0x0`), and clean return to `pspDebugScreen` hello; isolated `vprobe/EBOOT.PBP` passed (`drv=PSP`, `480x272`, renderer `PSP`) and confirmed `sceGuInit`/`sceGuClearDepth` GU ownership risk in `sdl_video_probe.map`, backing native GU + `sceCtrl` in production. Physical PSP hardware remains pending device availability. Handed off to M05 Lifecycle and clock.

## M05 Lifecycle and clock (PASSED)

After M04, inspect src/MacSrc/Shock.c:145, src/GameSrc/mainloop.c:125, src/GameSrc/tickcount.c TickCount. Deliver port/platform.h, port/psp/lifecycle.c, port/psp/main.c.

Define start, now_ms, suspend, resume and stop with one owner. Queue callback flags, convert elapsed ticks using wide intermediates and drain in reverse order. Keep hello runnable.

Verified 2026-12-19 — `port/platform.h`, `port/psp/lifecycle.c`, `port/psp/main.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, and `port/tests/M05.cmake` passed: single-owner lifecycle/clock converts elapsed ms via 64-bit `(ms * 100ULL) / 357ULL` across 32-bit wrap boundaries (`42,949,673` ms and `0xFFFFFFFF` ms), unwinds failed `start` in reverse (`I0I1I2S1S0`), ignores duplicate suspend/resume/stop, absorbs 60s sleep and clamps 5s stalls (`absorbed=64900`), and matches host fixture byte-for-byte in `PPSSPPHeadless` `v2.0.1` alongside live `sceKernelGetSystemTimeWide` ticks (`LIVE_CLOCK: ms=100 ticks=28`). Physical PSP hardware remains pending device availability. Handed off to M06 Resource paths.

## M06 Resource paths (PASSED)

After M05, inspect src/MacSrc/Modding.c AddResourceFile, src/Libraries/RES/Source/caseless.c, resfile.c. Deliver port/paths.h, port/psp/paths.c.

Define read and write roots. Resolve res/data case once, bound component lengths and reject traversal. Test open, seek and close through adapter with synthetic file before RES integration.

Verified 2026-12-19 — `port/paths.h`, `port/psp/paths.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M06.cmake` passed: bounded read/write roots (`PORT_PATH_MAX=256`, `PORT_COMPONENT_MAX=64`), once-per-init `res/data` case resolution (`DaTa`), traversal/absolute/oversized rejections (`-3`, `-2`), duplicate-case detection (`-5`), read-only save path rejection (`-6`) preserving original `curr.dat` (`ORIGINAL_SAVE_V1`), and `port_file_{open,read,seek,tell,close}` on mixed-case synthetic file (`slice=M06_TEST`, `tail=6789`), matching host and `PPSSPPHeadless v2.0.1` byte-for-byte. Physical PSP hardware remains pending device availability. Handed off to M07 Control classifier.

## M07 Control classifier (PASSED)

After M06, inspect src/GameSrc/movekeys.c parse_motion_key, src/MacSrc/Prefs.c:551–575. Deliver port/pad.h, port/pad.c.

Define timestamped samples, ownership and action edges. Implement complete input plan conflict table, neutral gates, radial scaling and configurable timers. Serialize traces for host replay.

Verified 2026-12-19 — `port/pad.h`, `port/pad.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M07.cmake` passed: 12 ms debounce with onset preservation, 200 ms tap/hold deadline advancement before equality release, Circle+D-pad chord/stance/lean/suppression table, opposing D-pad and L+R neutral gates, Start>Select, radial nub deadzone hysteresis (`0.18`/`0.14`) with 400 ms `>0.8` boost, context-switch neutral gate/hold release, duplicate timestamp ignore, and queue overflow safe cancel produce identical serialized traces (`132:JUMP,500:WEAP_NEXT,811:LOOK,1100:STANCE_UP,1500:LEANL_DN,1562:LEANL_UP,2212:MENU`) across 15/30/60 Hz and match host/`PPSSPPHeadless v2.0.1` byte-for-byte. Physical PSP hardware remains pending device availability. Handed off to M08 Pad and pointer transport.

## M08 Pad and pointer transport (PASSED)

After M07, inspect src/Libraries/INPUT/Source/sdl_events.c pump_events, mouse.c:655, src/Libraries/UI/Source/event.c uiPoll. Deliver port/psp/controller.c, port/pointer.c, port/pointer.h.

Read native samples into bounded queue, apply classifier once per generation. Produce logical mouse motion, button pairs and capture using shared viewport. Instrument sample loss with mock UI sink.

Verified 2026-12-19 — `port/pointer.h`, `port/pointer.c`, `port/psp/controller.c`, `port/pad.c` (`nub_require_neutral` fix), `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M08.cmake` passed: shared `320x200 -> 480x272` viewport (`dst=(22,0,435x272)`), all-corner clamping `(0,0)`..`(319,199)`, 15 ms short tap, squared-magnitude fine drift + 400 ms boost, held drag + nested owner switch releasing `LEFT_UP` to old owner and restoring coords without gameplay leakage, generation-token duplicate-pump suppression, and live `sceCtrl` sampling + disconnect recovery (`CTRL_LIVE: samples=3 dropped=0 gens=1 disc_rec=OK`), matching host and `PPSSPPHeadless v2.0.1` byte-for-byte. Physical PSP hardware remains pending device availability. Handed off to M09 GE display.

## M09 GE display (PASSED)

After M08, inspect src/MacSrc/Shock.c SDLDraw, REFERENCES.md E/G. Deliver port/psp/ge.c, port/psp/ge.h.

Reserve VRAM offsets and aligned list, implement begin, finish, fence and swap. Clear alternating colors with four corner markers, add guard checks and teardown.

Verified 2026-12-19 — `port/psp/ge.h`, `port/psp/ge.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M09.cmake` passed: native `sceGu`/`sceGe` double-buffered `GU_PSM_8888` (`1,392,640` bytes VRAM < 2 MB eDRAM) + 64-byte aligned 256 KB display list, zero GL headers/calls in `ge.c`, undersized (`-3`) and unaligned (`-2`) guard rejections, 1010 alternating frames with 4 `GU_SPRITES` corner markers + mid-run `port_ge_suspend`/`port_ge_resume` (`resumes=1`, `max_list=212`), and non-video SDL coexistence (`sdl_coexist=1`) verified in `PPSSPPHeadless v2.0.1` and host. Physical PSP hardware remains pending device availability. Handed off to M10 Indexed frame transport.

## M10 Indexed frame transport (PASSED)

After M09, inspect src/MacSrc/ShockBitmap.c SetupOffscreenBitmaps, src/MacSrc/Shock.c SetSDLPalette. Deliver port/frame.h, port/psp/present.c.

Define borrowed frame and palette generations, implement pitched staging and CLUT strips per graphics plan. Share exact viewport with pointer. Test CPU conversion fallback when T8 fails.

Verified 2026-12-19 — `port/frame.h`, `port/psp/present.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M10.cmake` passed: borrowed `PortIndexedFrame` + `PortPalette256` with `GU_PSM_T8` + `GU_PSM_8888` CLUT staging (`sceGuClutLoad`/`sceGuTexImage`/`sceGuTexFlush`/`sceGuDrawArray`) and `GU_PSM_5551` CPU16 fallback, shared `320x200 -> 480x272` viewport (`dst=(22,0,435x272)`), padded checkerboard (`pitch=384`, `idx=0x1e05a651`), palette-only fade (`0x98729b1f -> 0xa9fc94cc`), cutscene index 255 toggle (`0x6ad96b03`), invalid pitch rejection (`-2`), CPU16 fallback (`0x04099d88`), and `640x480` 2-strip rendering verified with byte-for-byte host/`PPSSPPHeadless v2.0.1` parity. Physical PSP hardware remains pending device availability. Handed off to M11 Canvas and fonts.

## M11 Canvas and fonts (PASSED)

After M10, inspect src/GameSrc/screen.c:152, src/Libraries/2D/Source/ctxmac.h gr_set_font, src/GameSrc/gamestrn.c get_string. Deliver port/psp/canvas.c, port/psp/canvas.h.

Link minimal flat8 and font paths with indexed storage. Bind rowbytes and palette lifetimes, render synthetic glyphs, clipped text and cursor to frame transport.

Verified 2026-12-19 — `port/psp/canvas.h`, `port/psp/canvas.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, `port/psp/ge.c` (`SHOCKOLATE_GE_SDL_COEXIST` guard), and `port/tests/M11.cmake` passed: linked Shockolate `2D_LIB` + `GR_LIB` (`shockolate_psp_2d`, `shockolate_psp_gr`) natively with zero `libGL`/`libSDL2`/`libpspvram` in `shockolate_psp.map` (`456,784`-byte ELF), bound `gScreenAddress`/`gScreenRowbytes`/`SetSDLPalette` to `PortCanvas` + `PortPalette256`, verified pitched `320x200` (`pitch=384`) sentinel preservation (`pad=1`), clipped synthetic `grs_font` (`gr_set_font` + `gr_set_cliprect` + `gr_string`), bounded missing-glyph fallback (`?`), cursor, and `port_present_frame` GE output (`idx=0xb1603d15`, `pres_crc=0x1305da88`) matching desktop `lib2D_LIB.a` byte-for-byte in `PPSSPPHeadless v2.0.1`. Physical PSP hardware remains pending device availability. Handed off to M12 Bitmap resources.

## M12 Bitmap resources (PASSED)

After M11, inspect src/GameSrc/citres.c master_load_bitmap_from_res, src/Libraries/RES/Source/resload.c:93, lzw.c. Deliver port/psp/resources.c, port/resources.h.

Connect paths to RES read subset. Validate lengths, instrument locks and scratch, decode raw and RSD8 fixtures, cap cache and release between levels.

Verified 2026-12-19 — `port/resources.h`, `port/psp/resources.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M12.cmake` passed: connected `PortPaths` mixed-case archive open/read to bounded `LG Res File v2` reader (`port_res_archive_*`), alignment-safe `FrameDesc` + bounds-checked `port_res_rsd8_unpack_safe` (tested on odd-offset `+1` input, zero unaligned `uint32_t*` derefs), bounded cache with lock pinning (`evict=1`, `skips=3`, forced eviction returns `PORT_RES_ERR_CACHE_FULL` without freeing pinned entries), truncated stream rejection (`-4`), level release preserving pinned data, and exact raw (`0x5c1e1a51`) + RSD8 (`0x472b6ab7`) CRC/anchor parity between host and `PPSSPPHeadless v2.0.1`. Physical PSP hardware remains pending device availability. Handed off to M13 Object interpreter safety.

## M13 Object interpreter safety (PASSED)

After M12, inspect src/Libraries/3D/Source/interp.c g3_interpret_object, clip.c, matrix.c. Deliver port/model_read.h, src/Libraries/3D/Source/interp.c.

Trace bytecode bounds and opcode argument widths. Introduce checked alignment-safe reads where needed, separate runtime handles from serialized offsets. Run same model through CPU transform and clip.

Verified 2026-12-19 — `port/model_read.h`, `src/Libraries/3D/Source/interp.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M13.cmake` passed: linked Shockolate `3D_LIB` (`shockolate_psp_3d`) natively with zero OpenGL/SDL wrappers in `shockolate_psp.map`, replaced unaligned pointer casts and `N_RES_POINTS * 4` 64-bit `resbuf` memset in `interp.c` with alignment-safe bounds-checked `model_read_*` / `g3_interpret_object_checked` + separated runtime `parm_handle_tab`, verified synthetic 3D model bytecode across aligned, `+1`, and `+3` odd byte addresses (`polys=2`, `order=0x4000dc0f`, `crc=0x9bd440c7`, 4 landmarks matched) and rejected invalid opcodes (`0xff`, NULL slot `0x13`) and OOB jumps cleanly, matching desktop `lib3D_LIB.a` + `lib2D_LIB.a` byte-for-byte in `PPSSPPHeadless v2.0.1`. Physical PSP hardware remains pending device availability. Handed off to M14 World frame.

## M14 World frame (PASSED)

After M13, inspect src/GameSrc/frmain.c fr_rend, frterr.c, rendtool.c:435, gamerend.c gamesys_draw_func, render.c render_run. Deliver port/psp/scene.c, port/psp/scene.h.

Link software traversal with deterministic static room harness. Bind callback tables and frame sink, preserve clipping, camera, overlaps, palette effects and HUD composition. Add real room capture when level loader lands.

Verified 2026-12-19 — `port/psp/scene.h`, `port/psp/scene.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M14.cmake` passed: linked Shockolate `fr*` software renderer (`shockolate_psp_fr`: `cone.c`, `frcamera.c`, `frclip.c`, `frcompil.c`, `frmain.c`, `frobj.c`, `frpipe.c`, `frpts.c`, `frsetup.c`, `frtables.c`, `frterr.c`, `frutil.c`) cleanly with zero OpenGL/SDL/VRAM dependencies in `shockolate_psp.map`, bound `fr_set_global_callbacks` and `fr_get_tmap`/`fr_get_idx` to a static 10x10 chamber + pillar/step + procedural 64x64 textures & CLUT, verified `fr_rend` software traversal (`samp=740` faces, `room=0xba7b091e`, yaw `0x5faee5fa`), HUD reticle (`hud=0x2c1ad8a1`), overlapping inset camera (`ovl=0x9b00576f`), `FR_SFX_STATIC`/`FR_SFX_VHOLD` effects (`0xb186d70b`, `0x1040d277`), invalid/OOM camera alloc rejection (`cam_err=(-2,-3)`), and native GE presentation (`pres=0x69ff78a6`), matching host x86_64 byte-for-byte in `PPSSPPHeadless v2.0.1`. Physical PSP hardware remains pending device availability. Handed off to M15 World loading.

## M15 World loading (PASSED)

After M14, inspect src/GameSrc/saveload.c load_current_map, archiveformat.c, gamewrap.c decode_player, objsim.c obj_init. Deliver port/psp/world.c, port/world.h.

Open private archive through RES adapter. Decode one map with objects using existing formats. Validate IDs, dispose partial state, bind world to room harness and cycle levels.

Verified 2026-12-19 — `port/world.h`, `port/psp/world.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M15.cmake` passed: linked `src/GameSrc/archiveformat.c` natively alongside bounds-checked 14-bit LZW expansion (`port_world_lzw_expand_safe`) and alignment-safe `ResDecode`, opened private `ARCHIVE.DAT` through `PortPaths` + `PortResArchive`, decoded and validated Citadel Level 1 (`ver=11/27`, `open=1184`, `obj=721`, `ref=842`, `map=0xec3a1cc5`, `objs=0x6710c05d`, bound `fr_rend` room `0x97ca2baa`), cycled to Level 2 (`open=1090`, `obj=594`, `ref=752`, `map=0xcbe5debe`, room `0x0351ba41`), reloaded Level 1 identically (`room=0x97ca2baa`, `map=0xec3a1cc5`), decoded `CURRSAVE.DAT` player (`pl=(0,32,lvl=3)`), rejected corrupt archive (`-7`) and corrupt LZW (`-5`) cleanly without leaks, confirmed zero OpenGL/SDL/VRAM in `shockolate_psp.map`, and matched desktop x86_64 byte-for-byte in `PPSSPPHeadless v2.0.1`. Physical PSP hardware remains pending device availability. Handed off to M16 Simulation clock and events.

## M16 Simulation clock and events (PASSED)

After M15, inspect src/GameSrc/gameloop.c game_loop, gamesys.c gamesys_run, schedule.c compare_tstamps, trigger.c comparator_check. Deliver port/psp/simulation.c, port/simulation.h.

Connect fixed trace clock to update_state and existing event dispatch in loaded world. Preserve pause gates and quest data, record deterministic event IDs and times.

Verified 2026-12-19 — `port/simulation.h`, `port/psp/simulation.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M16.cmake` passed: linked upstream `src/GameSrc/gametime.c` (`update_state`, `suspend_game_time`, `resume_game_time`, `update_level_gametime`) and `src/Libraries/DSTRUCT/Source/pqueue.c` (`shockolate_psp_sim`, zero OpenGL/SDL/VRAM in `shockolate_psp.map`), connected fixed trace clock and loaded Citadel Level 1 (`ARCHIVE.DAT`) world state to `run_schedules()` (`TRAP_SCHED_EVENT` -> `DOOR_SCHED_EVENT`), enforced `game_paused`/`time_passes` pause gates (`pause_skip=13`, `ERR_NOEFFECT`), `comparator_check` questbit/questvar gating (`qv=4`), effect countdowns (`fr_solidfr_time`, `fr_sfx_time`), timed switch & door sequence (`door=3 trap=6 qv=4 ev=2 e0=(4,ts=0x0048,gt=1180,f=3) e1=(3,ts=0x0055,gt=1380,f=0) crc=0x95909f0e`), and 16-bit `TICKS2TSTAMP` wrap (`0xFFF0 -> 0x0010`, `pre=(0xfff8@0xfffa) post=(0x0006@0x0008) crc=0xbff20662`) with zero duplicates or leaks, matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`M16_TEST_EXIT=0`). Physical PSP hardware remains pending device availability. Handed off to M17 AI and collision.

## M17 AI and collision (PASSED)

After M16, inspect src/GameSrc/newai.c ai_run, pathfind.c request_pathfind, physics.c cit_collision_callback, src/Libraries/EDMS. Deliver port/psp/actors.cpp, port/actors.h.

Link EDMS and FIXPP, expose C bridge only where needed. Run normal game_loop order with seeded AI, movement and collision callbacks. Record state hashes per tick.

Verified 2026-12-19 — `port/actors.h`, `port/psp/actors.cpp`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, `port/psp/scene.c`, `port/psp/simulation.c`, and `port/tests/M17.cmake` passed: linked upstream `FIXPP` (`fixpp.cpp`), `EDMS` (`interfac.cc`, `collide.cc`, `intrsect.cc`, `globals.cc`, `phy_tool.cc`, `soliton.cc`, `MODELS/*` with PSP MIPS `Fixpoint(int)`/`int32_t` shims), and `GameSrc` (`pathfind.c`, `tfdirect.c`, `tfutil.c`) cleanly with zero OpenGL/SDL/VRAM in `shockolate_psp.map`, verified Citadel Level 1 (`ARCHIVE.DAT`) + locked-door BFS pathfinding (`blk=0 open=3`), 56-tick `EDMS_ai_control_robot` waypoint convergence (`x=0x00066e1f y=0x00048000 dist=0x00001763 crc=0xd31202d2`), closed door collision blocking (`door=102 stop_x=0x0006f8a6`), `EDMS_beam_weapon` open-line hit (`h1=20 x=0x00050000 dmg=25`) vs solid-wall block (`h2=0 dmg=0 hp=75`), and bounded sub-step CPU spike stability (`spike=0x07d40b1d`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`M17_TEST_EXIT=0`). Physical PSP hardware remains pending device availability. Handed off to M18 Gameplay integration.

## M18 Gameplay integration (PASSED)

After M17, inspect src/GameSrc/input.c input_chk and fire_player_weapon, movekeys.c process_motion_keys, mouselook.c mouse_look_physics, mainloop.c mainloop. Deliver port/psp/play.c, port/psp/main.c, src/GameSrc/mainloop.c.

Connect mode dispatch and single input pump, target use and fire at current aim, feed motion and look separately. Route SDLDraw through frame sink. Launch controlled gameplay fixture and return to shell.

Verified 2026-12-19 — `port/psp/play.c`, `port/psp/main.c`, `src/GameSrc/mainloop.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, and `port/tests/M18.cmake` passed: wired Shockolate `src/GameSrc/mainloop.c` (`mainloop_step`, `SHOCKOLATE_PSP_MAINLOOP` single generation-gated pump, preserving desktop `systemshock` unchanged) with `port/psp/play.c` (`SETUP_LOOP -> GAME_LOOP -> QUIT_LOOP` `transitions=3 setup=2 game=80`), zero OpenGL/SDL wrappers in `shockolate_psp.map`, single-pump duplicate suppression (`pump=79/83 dup_blk=4`), `SDLDraw` native GE frame sink (`draw=82 pres=0x64832873`), separate motion vs. look & input-order invariance (`order=0x69c9e589`), and exact action-count parity (`move=2 cyb=2 jmp=1 lean=2 stance=4 lnt=2 wpn=2 use=2/1 atk=4/1(hp=0) pse=8 trace=0xf7c2301e`, invalid use/attack harmless) matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`M18_TEST_EXIT=0`). Physical PSP hardware remains pending device availability. Handed off to M19 Menus and inventory.

## M19 Menus and inventory (PASSED)

After M18, inspect src/GameSrc/setup.c, invent.c push_inventory_cursors, newmfd.c, src/Libraries/UI/Source/event.c uiPoll. Deliver port/psp/menu.c, port/menu.h.

Enter setup at boot, register focus stack for main menu, inventory, map, MFD and dialogs. Connect pointer events, drag capture and scrolling, map unhandled right tap to reject.

Verified 2026-12-19 — `port/menu.h`, `port/psp/menu.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M19.cmake` passed: pure-native GE + `2D_LIB` + `PortPad` + `PortPointer` focus stack (`SETUP`, `GAMEPLAY`, `MAIN_MENU`, `INVENTORY`, `MAP`, `MFD`, `DIALOG`, zero `libUI_LIB.a`/`libSDL2.a`/`libGL.a` in `shockolate_psp.map`), `push_inventory_cursors`/`pop_inventory_cursors` counters (`cur=1/1`), slot drag capture/swap & out-of-bounds cancel (`drag=1/1`), keypad `451` accept (`kp=451(acc=1)`), `L`/`R` scrolling & MAP zoom (`scroll=1/3 zoom=3 scr=1`), right-tap inspect vs. unhandled right-tap-to-reject modal pop (`right=1/rej=1`), invisible focus rejection (`PORT_MENU_ERR_INVISIBLE` `inv_blk=1`), and zero held-transition fire/move leakage (`leak=0/0`, `pres=0xeb687e1b`, `crc=0xc0da2f24`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`M19_TEST_EXIT=0`). Physical PSP hardware remains pending device availability. Handed off to M20 Mini-games and text.

## M20 Mini-games and text (PASSED)

After M19, inspect src/GameSrc/mfdgames.c mfd_games_handler:243–267 and 1439–1443, src/GameSrc/gamewrap.c saveload_string. Deliver src/GameSrc/mfdgames.c, port/psp/text.c, port/psp/minigame.c.

Extract GamesMenu transition for stop action, forward modified click via Triangle. Build pointer character grid and bounded edit buffer for keyboard-only fields.

Verified 2026-12-19 — `src/GameSrc/mfdgames.c`, `port/psp/minigame.c`, `port/psp/text.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M20.cmake` passed: extracted `mfd_games_enter_menu`, `mfd_games_stop_to_menu`, and `mfd_games_split_modified_click` in `mfdgames.c` (verified in desktop `libGAME_LIB.a` / `systemshock`), pure-native GE + `2D_LIB` + `PortPad` (`PORT_CTX_MINIGAME` / `PORT_CTX_UI`) + `PortPointer` minigame and pointer-keyboard text entry (zero `libUI_LIB.a`/`libSDL2.a`/`libGL.a` in `shockolate_psp.map`), Pong playfield simulation (`ticks=30 pad=40 bounces=1 score=0 pres=0x04f26170`), Triangle modified click vs unmodified Cross (`mod=1/1`), `GamesMenu` transition (`gbox=1`), long-hold Circle non-stop + short Circle stop-once without parent MFD pop or right-click conflict (`cstop=1 pops=0 rblk=4 crc=0x940b7d89`), full-length `player_struct.name[20]` (`19/19`) accept + `saveload_string[30]` (`14/29`) right-tap & CNL cancel restoring backup, overflow blocking (`ovf=4`), and handled key-grid right-tap (`right=1/1 pres=0xd02d008e crc=0x2cc1b2ec`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`M20_TEST_EXIT=0`). Physical PSP hardware remains pending device availability. Handed off to M21 Audio output and SFX.

## M21 Audio output and SFX (PASSED)

After M20, inspect src/MacSrc/SDLSound.c snd_start_digital and snd_sample_play, src/GameSrc/sndcall.c. Deliver port/audio.h, port/psp/audio.c.

Use M04 device result to open one sink, preallocate voice handles and mix ring. Preserve stop, pan, volumes and sample ownership. Silence on underflow and drain on suspend.

Verified 2026-12-19 — `port/audio.h`, `port/psp/audio.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M21.cmake` passed: single-sink `48000 Hz` stereo S16 mixer using native `sceAudioSRCChReserve`/`sceAudioSRCOutputBlocking`/`sceAudioSRCChRelease` (`pspaudio`, zero `libSDL2.a`/`libGL.a`/`libUI_LIB.a` in `shockolate_psp.map`), 16 generation-tagged preallocated voices + 4096-frame mix/aux rings + borrowed/copied sample ownership, close & clean device reopen (`open=2 reopen=1`), invalid/stale handle safety (`inv=4`), impulse stereo panning & staggered concurrent timing (`l=964347 rl=7654 conc=964417/723464 r=723330 crc=0xd80386bb`), underflow zero-silence padding (`und=3 sil=448`), and suspend ring drain (`drain=1`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`M21_TEST_EXIT=0`). Physical PSP hardware remains pending device availability. Handed off to M22 Renderer profile decision.

## M22 Renderer profile decision (PASSED)

After M21, inspect src/MacSrc/OpenGL.cc draw_vertex and opengl_bitmap, src/GameSrc/frpipe.c. Deliver port/psp/ge_metrics.c, port/renderer-decision.md.

Time dense world and HUD separately, capture state transitions and upload bytes. Evaluate indexed route against budget. If draw-bound specify isolated ordered batch experiment for approval before replacing any path.

Verified 2026-12-19 — `port/psp/ge_metrics.c`, `port/renderer-decision.md`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M22.cmake` passed: separate dense world (`fr_render`) vs HUD (`2D_LIB`/`PortCanvas`) vs GE present (`GU_PSM_T8` `131072` B + `1024` B CLUT vs `CPU16` `262144` B fallback, `strips=1`, `st_hud=5`, `st_pres=3`, `crc=0x16e46d57`) profiling, incomplete-trace rejection (`rej=3`), and draw-bound blocking (`db_blk=1`): host (`world_us=2436 hud_us=10 t8_us=10624 cpu16_us=6949 total_us=13070 b30=1 b60=1`) and `PPSSPPHeadless v2.0.1` (`world_us=16535 hud_us=94 t8_us=64164 cpu16_us=46578 total_us=80793 b30=0 b60=0`, matching `GM_PROFILE` byte-for-byte, `M22_TEST_EXIT=0`). Working `T8_CLUT` and `CPU16_FALLBACK` paths retained; dependent performance signoff flagged blocked (`route=BATCH_EXPERIMENT`) with isolated ordered batch experiment specified in `port/renderer-decision.md`. Physical PSP hardware remains pending device availability. Handed off to M23 Speech and cutscenes.

## M23 Speech and cutscenes (PASSED)

After M22, inspect src/GameSrc/cutsloop.c cutscene_audiostream, audiolog.c, src/MacSrc/SDLSound.c. Deliver port/psp/stream.c, port/stream.h.

Stream bounded speech items and movie chunks into same sink. Drive palette frames against sample clock and handle skip, pause, EOF and cleanup.

Verified 2026-12-19 — `port/stream.h`, `port/psp/stream.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M23.cmake` passed: bounded U8-mono-to-48kHz-stereo streaming into the M21 `PortAudioSystem` sink (zero `libSDL2.a`/`libGL.a`/`libUI_LIB.a` in `shockolate_psp.map`), Intro cutscene driving 10 palette+video frames against audio sample clock with `0`-frame A/V drift + pause freeze + EOF buffer cleanup & palette restore (`frames=10 drift=0 pause=1 pal=4/3 pres=0x3aef8b3b`), truncated input cleanup (`trunc=1`), mid-cutscene skip buffer release & palette restore (`skip=1`), and audiolog speech EOF (`alog_ms=384 bufs=0 crc=0xc698a556`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`M23_TEST_EXIT=0`). Physical PSP hardware remains pending device availability. Handed off to M24 Music sequencing.

## M24 Music sequencing (PASSED)

After M23, inspect src/MacSrc/Xmi.c MyThread and ShutdownReadXMI, src/MusicSrc/MusicDevice.c, src/GameSrc/musicai.c. Deliver port/psp/music.c, port/music.h.

Connect theme changes to XMI scheduler, measure ADLMIDI cost and route synthesis into existing sink. Bound synchronization and join before shutdown.

Verified 2026-12-19 — `port/music.h`, `port/psp/music.c`, `port/psp/targets.cmake` (`shockolate_psp_adlmidi`), `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M24.cmake` passed: linked real upstream `ADLMIDI_LIB` (`adl_init`/`adl_setBank`/`adl_generate`/`adl_rt_*`, zero `libSDL2.a`/`libGL.a`/`libUI_LIB.a` in `shockolate_psp.map`) into the M21 `PortAudioSystem` sink with bounded mutex + thread join before shutdown (`join=1` + repeated-shutdown safe), rejected invalid bank `999999` preserving bank `45` (`bank_rej=1`), verified Theme 1 -> Theme 2 XMI transitions & note dispatch within 1 ms (`drift_ms=1 <= 21 ms` block, `sw=1 notes=4/2 samps=9216 crc=0x8fe25f6c` exact x86_64 host/`PPSSPPHeadless v2.0.1` parity, `M24_TEST_EXIT=0`), and measured real CPU risk: desktop `Nuked OPL3` took `28910 us` (`> 21333 us` real-time block budget on PPSSPP MIPS; `1886 us` host) whereas `DOSBox OPL3` took `2184 us` (`170 us` host) cleanly triggering the overload downshift guard (`downshift=1`). Physical PSP hardware remains pending device availability. Handed off to M25 Persistence and preferences.

## M25 Persistence and preferences (PASSED)

After M24, inspect src/GameSrc/gamewrap.c save_game, saveload.c save_current_map, src/MacSrc/Prefs.c GetPrefsPathFilename. Deliver port/psp/storage.c, port/storage.h.

Redirect settings and current archive to writable tree. Preserve enhanced player layout and legacy decoder. Write temporary sibling, close, verify, retain known good backup then replace and recover.

Verified 2026-12-19 — `port/storage.h`, `port/psp/storage.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M25.cmake` passed: redirected settings (`prefs.txt`) and save archives (`CURRSAVE.DAT` / `LEGACY32.DAT`) strictly to `PortPaths` writable tree leaving read-only `DATA` untouched (`zero libUI_LIB.a/libSDL2.a/libGL.a` in `shockolate_psp.map`), Desktop↔PSP byte-for-byte round-trip across inventory, questbits/questvars, map geometry CRC, and preferences via enhanced `PlayerLayout_M64` (`prefs=75/90 m64=64 inv=24/2 qv=9 qb=0x5a map=0xec3a1cc5 crc=0x3aeb6377`), legacy `PlayerLayout_M32` fixture + live `DATA/CURRSAVE.DAT` decode (`leg32=32 real_save=M32(lvl=3)`), simulated full-disk (`fd=-3`) and mid-write interruption (`ir=-4`) preserving previous save, and corrupted target recovery from `.bak` (`bak=1`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`M25_TEST_EXIT=0`). Physical PSP hardware remains pending device availability. Handed off to M26 Memory and timing.

## M26 Memory and timing (PASSED)

After M25, inspect src/GameSrc/cybmem.c:150, frsetup.c:449, src/Libraries/RES/Source/resload.c:93. Deliver port/psp/metrics.c, port/benchmark.md.

Run memory plan scenes, record map, stacks, decoder peaks and frame percentiles. Apply one measured cache or allocation fix if needed, rerun identical traces.

Verified 2026-12-19 — `port/psp/metrics.c`, `port/benchmark.md`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M26.cmake` passed: ELF static+BSS `4,746,413` bytes (`4.53 MiB < 5 MiB` budget), GE eDRAM `1,360 KiB` FB/depth + `256 KiB` DL (`< 2,048 KiB`), zero `libUI_LIB.a`/`libSDL2.a`/`libGL.a` in `shockolate_psp.map`, fragmentation churn (`1,152 KiB`), injected OOM unwind (`oom=1 cam_oom=1` zero leak), measured allocation+LRU cache fix across identical 24-frame traces (`alloc=144->8 hits=140/144 crc=0x77112233`, `tile_avg=858->23 us` host / `5678->159 us` PSP), and active-scene percentiles (`scene_p50=2205 p95=2423 max=2978 us` host; `scene_p50=14601 p95=16746 max=17686 us <= 33333 us` in `PPSSPPHeadless v2.0.1`, `M26_TEST_EXIT=0`). Physical PSP hardware remains pending device availability. Handed off to M27 Campaign regression.

## M27 Campaign regression (PASSED)

After M26, inspect src/GameSrc/mainloop.c citadel_loops, gamewrap.c closedown_game, src/GameSrc/cyber.c. Deliver port/campaign.md, port/tests/campaign.tsv.

Record private save IDs and trace normal progression, level returns, hacking, cyberspace, death, load, end sequence and restart. Compare desktop progression and optional hardware functions.

Verified 2026-12-19 — `port/campaign.md`, `port/tests/campaign.tsv`, `port/psp/main.c`, `port/psp/CMakeLists.txt`, and `port/tests/M27.cmake` passed: 7-stage campaign trace (`campaign.tsv`) exercising private `DATA/ARCHIVE.DAT` levels L1 (`0xec3a1cc5`), L2 (`0xcbe5debe`), L6 Executive, L9 Bridge, Cyberspace L10 (`cyber=1`), private `DATA/CURRSAVE.DAT` (`save=M32(lvl=3)`), keypad `451` unlock, optional hardware bits (`hw=0x0f`), late scripted prerequisite gate (`late_gate=1`), death cleanup, corrupt `BADSLOT.DAT` rejection (`bad_slot=-5`), valid `CAMPSLOT01.DAT` reload (`rel=0xcbe5debe`), Endgame stream EOF + palette restore + restart (`restart=OK`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`M27_TEST_EXIT=0`, zero `libUI_LIB.a`/OpenGL/SDL/VRAM in `shockolate_psp.map`). Physical PSP hardware remains pending device availability. Handed off to M28 Package and device.

## M28 Package and device (PASSED)

After M27, inspect port/psp/CMakeLists.txt, README.md:34–59. Deliver port/package.cmake, port/device.md.

Build clean PBP staging tree with code and license allowlist, verify digest, test missing data message then private data. Run platform boot and performance protocol on emulator and authorized devices.

Verified 2026-12-19 — `port/package.cmake`, `port/device.md`, `port/psp/main.c`, `port/psp/CMakeLists.txt`, and `port/tests/M28.cmake` passed: clean allowlist PBP staging tree in `.port/package/PSP/GAME/SHOCKOLATE/` (`EBOOT.PBP`, `COPYING.txt`, `LICENSE`, `README.md`, `DATA/README_DATA.txt`), `EBOOT.PBP` `SHA256=888bd3a3ca36114a44444544063b346257e6e5576888029b9d88fa8ad33ebf5d`, zero commercial assets shipped, clean missing-data boot (`DATA_CHECK: MISSING`) and 3 identical cold boots on private `DATA/` in `PPSSPPHeadless v2.0.1` (`CAMP_CHECK: stages=7 bad_slot=-5 late_gate=1 qb=0x0f hw=0x0f restart=OK`, `1,385,388`-byte EBOOT ELF, zero `libUI_LIB.a`/OpenGL/SDL/VRAM in `shockolate_psp.map`, `M28_TEST_EXIT=0`). Physical PSP hardware remains `UNVERIFIED ON PHYSICAL HARDWARE` pending authorized device availability. Handed off to M29 Release record.

## M29 Release record (PASSED)

After M28, inspect port/device.md, port/requirements.md, LICENSE, COPYING.txt. Deliver port/release.md, port/manifest.tsv.

Rebuild from pinned inputs, compare manifest and licenses, document controls, save backup, setup, known limitations and rollback. Link evidence by commit and device.

Verified 2026-12-19 — `port/release.md`, `port/manifest.tsv`, `port/psp/CMakeLists.txt`, `port/psp/main.c`, and `port/tests/M29.cmake` passed: independent clean rebuild of `.port/desktop/systemshock` (`-DFETCHCONTENT_FULLY_DISCONNECTED=ON`) and two independent `.port/psp` Release builds matched `.port/package/PSP/GAME/SHOCKOLATE/EBOOT.PBP` bit-for-bit (`SHA256=d14955ec1178ba50d64334e0cd0c7323c441b5ee2a68bd3e842d066e9c366c6f`, `1,385,388`-byte stripped ELF), all `21` manifest rows verified by size + SHA-256, `COPYING.txt` and `LICENSE` confirmed verbatim GNU GPL v3, zero `libUI_LIB.a`/`libSDL2.a`/`libGL.a`/`libpspvram.a` in `shockolate_psp.map`, zero commercial assets in `.port/package`, and clean-install `PPSSPPHeadless v2.0.1` missing-data (`DATA_CHECK: MISSING`) + private-data (`CAMP_TEST: PASS (0)`) boots passed (`M29_TEST_EXIT=0`). Physical PSP hardware remains `UNVERIFIED ON PHYSICAL HARDWARE` pending authorized device availability. Release evidence retained; awaiting further direction.
