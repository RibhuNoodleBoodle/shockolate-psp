# Shockolate PSP • 2026-12-19

M01–10 passed. M11–29 gates remain pending. Next task: `implementation_prompts/11_canvas_and_fonts.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M09 (`6b490ad`..`e8fab0a`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–10 verified:
- M01–09 (`6b490ad`..`e8fab0a`): desktop baseline, SDK smoke, split targets/ABI, SDL2 non-video/GU isolation, lifecycle/clock, resource paths, control classifier, pad/pointer transport, native GE display.
- M10: indexed frame transport (`port/frame.h`, `port/psp/present.c`, `port/tests/M10.cmake`, `M10_TEST_EXIT=0`): native `GU_PSM_T8` + `GU_PSM_8888` CLUT staging & `GU_PSM_5551` CPU16 fallback, shared viewport (`dst=(22,0,435x272)`), padded checkerboard, palette-only fade, index 255 toggle, invalid pitch rejection, and `640x480` multi-strip draw verified with host/`PPSSPPHeadless v2.0.1` parity.
- Physical PSP hardware verification remains pending authorized device availability.
