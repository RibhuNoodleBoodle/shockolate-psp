# Evidence register • 2026-12-19

Consulted online on the date above. SDK dates identify the generated header snapshots served by the site. They differ across pages and do not pin a single SDK installation. Living pages expose no immutable revision in the retrieved text. Record the actual SDK revision and library hashes in M02–04 before relying on binary compatibility.

* [A • PSP architecture, Copetti](https://www.copetti.org/writings/consoles/playstation-portable/) — living secondary hardware analysis, lines 124, 151, 285–287 in retrieved text. MIPS-derived CPU, model RAM differences, GE eDRAM and main-memory lists.
* [B • PSPDEV Basic Programs](https://pspdev.github.io/basic_programs.html) — live examples, hello world, graphics and callback sections. CMake, PBP location, screen dimensions and exit callback. Later SDL examples use different signatures from SDL2.
* [C • PSPDEV projects](https://pspdev.github.io/contributing.html) — live toolchain and package inventory including SDL2. [D • SDL2 PSP README](https://wiki.libsdl.org/SDL2/README-psp) — SDL2 branch, CMake toolchain, PPSSPP, keyboard and dialog TODOs. Neither establishes which binary is installed.
* [E • pspgu.h](https://pspdev.github.io/pspsdk/pspgu_8h.html) 2026-02-25 and [source](https://pspdev.github.io/pspsdk/pspgu_8h_source.html) 2026-07-01 — GU_PSM_T8, draw, sync, start/finish, swap, texture and CLUT signatures.
* [F • pspctrl.h](https://pspdev.github.io/pspsdk/pspctrl_8h_source.html) 2026-07-29 — SceCtrlData, sampling mode and positive reads. [G • pspdisplay.h](https://pspdev.github.io/pspsdk/pspdisplay_8h.html) 2026-07-29 — vblank wait.
* [H • pspaudio.h](https://pspdev.github.io/pspsdk/pspaudio_8h_source.html) 2026-04-21 — channel reserve, blocking output and release.
* Local version evidence lives in research/SOURCE_INDEX.tsv. CMakeLists.txt:80–84 names SDL release-2.32.10. Direct retrieval of that tag's PSP README and SDL2 config header failed. No claims about compiled drivers derive from SDL3 examples.
