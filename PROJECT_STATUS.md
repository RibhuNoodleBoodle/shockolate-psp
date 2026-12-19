# Shockolate PSP • 2026-12-19

M01–13 passed. M14–29 gates remain pending. Next task: `implementation_prompts/14_world_frame.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M12 (`6b490ad`..`acbdd83`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–13 verified:
- M01–12 (`6b490ad`..`acbdd83`): desktop baseline, SDK smoke, split targets/ABI, SDL2 non-video/GU isolation, lifecycle/clock, resource paths, control classifier, pad/pointer transport, native GE display, indexed frame transport, Shockolate `2D_LIB` + `GR_LIB` canvas/fonts, bounded RES/RSD8 bitmap resources.
- M13: object interpreter alignment and bounds safety (`port/model_read.h`, `src/Libraries/3D/Source/interp.c`, `port/psp/targets.cmake`, `port/tests/M13.cmake`, `M13_TEST_EXIT=0`): linked Shockolate `3D_LIB` (`shockolate_psp_3d`) natively with zero OpenGL/SDL wrappers in `shockolate_psp.map`, replaced unaligned pointer casts and 64-bit `resbuf` memset in `interp.c` with alignment-safe bounds-checked `model_read_*` / `g3_interpret_object_checked` + separated runtime `parm_handle_tab`, verified synthetic 3D model bytecode across aligned, `+1`, and `+3` odd byte addresses (`polys=2`, `order=0x4000dc0f`, `crc=0x9bd440c7`, 4 landmarks matched), rejected invalid opcodes (`0xff`, NULL slot `0x13`) and OOB jumps cleanly, and matched desktop `lib3D_LIB.a` + `lib2D_LIB.a` byte-for-byte in `PPSSPPHeadless v2.0.1`.
- Physical PSP hardware verification remains pending authorized device availability.
