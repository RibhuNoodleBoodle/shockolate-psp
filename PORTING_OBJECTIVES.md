# Decision and acceptance

**Uncertain pending prototype.** Indexed software rendering and existing event dispatch make an incremental port plausible. Unknown address alignment, working set, synthesis cost and input ergonomics prevent a full viability claim. Treat PSP-1000 as the proposed minimum. Later-model-only support requires a new decision.

|Gate and purpose|Source and approach|Required evidence and risk|
|---|---|---|
|M01–06 reproducibility and safe boot|CMakeLists.txt, src/MacSrc/Shock.c and RES paths, separate build and service probes|Repeatable host link, target boot, clock and file fixtures. Missing drivers can block integration.|
|M07–14 readable and controllable frame|src/Libraries/INPUT, 2D, 3D and src/GameSrc/frmain.c, native input and GE indexed presentation|All mappings and pointer traces, matching fixture CRCs and landmarks per research plans. Packed reads and scaling are risks.|
|M15–20 preserve game behavior|src/GameSrc/gameloop.c, saveload.c, input.c, mfdgames.c, existing simulation and modal routing|Real room, matching event traces, functional combat, puzzles, inventory and mini-game stop. Focus leaks block progress.|
|M21–25 preserve media and saves|src/MacSrc/SDLSound.c, Xmi.c and src/GameSrc/gamewrap.c, single sink and compatible serializers|A/V sync, music transitions and bidirectional save tests including interrupted write. Budget pressure can force service changes.|
|M26–29 prove completion|src/GameSrc/mainloop.c, package and regression fixtures|Meet performance plan and campaign gates on authorized devices, reproducible data-free package. Emulator success alone is insufficient.|

Each range depends on all earlier gates. MILESTONE_PLAN.md gives individual tests and rollback. Non-goals include gameplay redesign, asset redistribution, new network features, desktop shader parity at any cost and premature optimization. Planning grants no implementation authorization.
