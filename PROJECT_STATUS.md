# Shockolate PSP • 2026-12-19

M01–14 passed. M15–29 gates remain pending. Next task: `implementation_prompts/15_world_loading.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M13 (`6b490ad`..`8b1006c`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–14 verified:
- M01–13 (`6b490ad`..`8b1006c`): desktop baseline, SDK smoke, split targets/ABI, SDL2 non-video/GU isolation, lifecycle/clock, resource paths, control classifier, pad/pointer transport, native GE display, indexed frame transport, Shockolate `2D_LIB` + `GR_LIB` canvas/fonts, bounded RES/RSD8 bitmap resources, object interpreter alignment/bounds safety.
- M14: software world frame renderer (`port/psp/scene.h`, `port/psp/scene.c`, `port/psp/targets.cmake`, `port/tests/M14.cmake`, `M14_TEST_EXIT=0`): linked Shockolate `fr*` + `cone.c` software traversal (`shockolate_psp_fr`) natively with zero OpenGL/SDL/VRAM dependencies in `shockolate_psp.map`, verified static room traversal (`samp=740`, `room=0xba7b091e`, yaw `0x5faee5fa`), HUD reticle (`hud=0x2c1ad8a1`), overlapping clipped sub-camera (`ovl=0x9b00576f`), `FR_SFX_STATIC`/`FR_SFX_VHOLD` effects (`0xb186d70b`, `0x1040d277`), safe camera failure handling (`cam_err=(-2,-3)`), and native GE presentation (`pres=0x69ff78a6`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1`.
- Physical PSP hardware verification remains pending authorized device availability.
