# Shockolate PSP • 2026-12-19

M01–25 passed. M26–29 gates remain pending. Next task: `implementation_prompts/26_memory_and_timing.md`.

Source baseline main dc3529780c4b14370695c4258f852b12d1424cab verified on origin, with M01–M24 (`6b490ad`..`f878a82`) pushed to `origin/main`. README.md and LICENSE modified. Source, build support, master prompt, `game/`, and `.port/` (`.port/sdk` `pspdev` v20261203, `.port/deps/SDL_mixer` 2.8.2, `.port/ppsspp/app` `v2.0.1`) are local untracked inputs.

M01–25 verified:
- M01–24 (`6b490ad`..`f878a82`): desktop baseline through M24 ADLMIDI music sequencing (`music.h`/`music.c`).
- M25: persistence and preferences (`port/storage.h`, `port/psp/storage.c`, `port/psp/main.c`, `port/psp/targets.cmake`, `port/psp/CMakeLists.txt`, `port/tests/M25.cmake`, `M25_TEST_EXIT=0`): `PortPaths` writable redirection (`prefs.txt` + `CURRSAVE.DAT`), Desktop↔PSP round-trip (`prefs=75/90 m64=64 inv=24/2 qv=9 qb=0x5a map=0xec3a1cc5 crc=0x3aeb6377`), legacy M32 + real `DATA/CURRSAVE.DAT` (`leg32=32 real_save=M32(lvl=3)`), full-disk/interrupted `.tmp` rejection & `.bak` recovery (`fd=-3 ir=-4 bak=1`), matching x86_64 host byte-for-byte in `PPSSPPHeadless v2.0.1` (`1,374,956`-byte EBOOT ELF, zero `libUI_LIB.a`/OpenGL/SDL/VRAM in `shockolate_psp.map`).
- Physical PSP hardware verification remains pending authorized device availability.
