# Google Hydrogen • 36 • GE sprites, models, lighting and effects

**PPSSPP targets 60 FPS (16.67 ms). Physical PSP targets 40 FPS (25.00 ms).** Measure each independently.

Build on 34's geometry and 35's cache. Read [the renderer contract](PSP_PERFORMANCE.md). Integrate the objects visible in a normal room, preserving gameplay state and visibility. Trace `src/GameSrc/frobj.c`, `objload.c`, `frterr.c`, `src/Libraries/3D/Source/interp.c`, `Bitmap.c` and the lighting and texture lookup paths. Confirm the linked PSP implementations before editing.

1. Translate billboard sprites, animated frames and polygon models into bounded GE commands. Preserve anchor points, camera-facing orientation, mirroring, model transforms, clipping and material selection. Keep the software interpreter's simulation and animation decisions. Avoid casting packed object records to word-aligned pointers.
2. Implement opaque, cutout and translucent passes with explicit depth and blend state. Preserve engine ordering for intersecting transparent surfaces. Fully transparent pixels must leave the depth buffer unchanged. Batch compatible materials without reordering dependent draws.
3. Reproduce palette-based shading, darkness, flashlight changes, fog, glowing surfaces and damage effects using measured GE techniques. Compare against the reference in bright and dark scenes. If smooth modulation changes color ramps or visibility, use bounded palette variants or an explicit fallback. Record unsupported effects and avoid silent omissions.
4. Preserve CPU hit testing and object selection. Keep picking, 360° views, security cameras and cyberspace on verified paths until individually supported. Count auxiliary software passes independently. Avoid a full main-view readback or second world render for interaction.

## Acceptance

Use deterministic views with enemies behind doors, overlapping sprites, a moving model, transparent barriers, animated textures and a flashlight toggle. Verify occlusion, silhouettes, color, interaction IDs and update timing against the reference. Run the packed-reference regression, cache pressure and combined list-capacity tests. Report GE coverage, CPU conversion cost, GPU waits and the slowest scenes. Provide 37 with a documented order for world, effects, weapon and HUD passes.
