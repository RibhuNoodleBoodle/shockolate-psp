# Shockolate PSP • 2026-12-19

M01–11 passed. M12–29 gates remain pending. Next task: `implementation_prompts/12_bitmap_resources.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M10 (`6b490ad`..`9061796`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–11 verified:
- M01–10 (`6b490ad`..`9061796`): desktop baseline, SDK smoke, split targets/ABI, SDL2 non-video/GU isolation, lifecycle/clock, resource paths, control classifier, pad/pointer transport, native GE display, indexed frame transport.
- M11: Shockolate `2D_LIB` + `GR_LIB` canvas/fonts (`port/psp/canvas.h`, `port/psp/canvas.c`, `port/tests/M11.cmake`, `M11_TEST_EXIT=0`): 100% native PSP build (zero `libGL`/`libSDL2`/`libpspvram` in map, `456,784`-byte ELF), pitched `320x200` (`pitch=384`) sentinel preservation, clipped synthetic `grs_font`, bounded missing-glyph fallback, cursor, and GE presentation matching desktop `lib2D_LIB.a` CRC (`0xb1603d15`) byte-for-byte in `PPSSPPHeadless v2.0.1`.
- Physical PSP hardware verification remains pending authorized device availability.
