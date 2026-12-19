# Proposed boundaries

Maintain existing desktop CMake and Zig entry points. Add standalone port/psp/CMakeLists.txt with explicit source membership, signed-char and alias flags, generated version include, SDK targets and no desktop dependency discovery. port/desktop.cmake is a host initial cache. Host tests exercise portable adapters with fixtures. Cross builds reuse C APIs and C++ internals via narrow C linkage. Keep private SDK, reviewed dependency sources, prefix, artifacts, traces and emulator under .port/. Do not package development inputs.

|Owner|Contract and lifetime|
|---|---|
|port/platform.h and port/psp/main.c|Own callback flags, initialization stack and clock. Mirror src/MacSrc/Shock.c main through setup and mainloop. Bind only ready services. Return errors to shell and unwind initialized dependencies in reverse order.|
|port/paths.h and port/resources.h|Resolve bounded asset IDs and private writable names. Keep RES decoder and reference locks. Release unlocked entries at frame/level boundaries. Reject malformed lengths before allocation.|
|port/pad.h and port/pointer.h|Timestamped native samples → context classifier → motion controls or UI queue, one owner per event. No SDL relative mouse capture on PSP. Share frame viewport.|
|port/world.h and port/simulation.h|Use existing map, actor, EDMS and schedule storage. Expose lifecycle and trace hooks only. No parallel world model. Game loop owns mutation.|
|port/frame.h and port/psp/ge.h|Borrow indexed pixels until staging copy completes. Snapshot palette generation and dimensions. GE owns list and buffers until fence. Rebind on mode changes.|
|port/audio.h and port/stream.h|Main loop queues voice and stream commands. Audio worker owns output ring. No file reads, blocking game locks or allocations in callback. Join before releasing sample storage.|
|port/storage.h|Version-aware gamewrap and saveload own bytes. Adapter owns paths, temporary writes, verification and recovery.|

Per frame handle lifecycle flags, sample input, preserve original mode dispatch and simulation gates, draw world and UI, stage before erasing temporary overlays and present. Polling inside modal loops uses the same generation. On suspend stop input and audio, drain GU and flush safe writes. On resume rebuild volatile display state and reset clock deltas. Log bounded errors without recursion. Prefer link-time service selection over scattered preprocessor branches. Where original files couple desktop symbols directly, audit the specific call and approve a minimal seam before expanding milestone scope.

Dependencies and new filenames in the plan are proposals. A shim must cover the actual link graph before enabling each slice. Mixed desktop translation units, missing SDL features or unsafe layouts warrant an additional tested extraction milestone if discovered.
