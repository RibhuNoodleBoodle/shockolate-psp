# Controls and event ownership

Source paths relative to src/. Libraries/INPUT/Source/sdl_events.c:56–89,482,819–989 translates SDL events into key and mouse queues, status, coordinates and look velocity. Audit mouse.c direct queries too. GameSrc/mainloop.c:125–164 calls input_chk before pump_events. input.c:352–355 invokes Libraries/UI/Source/event.c:799–885 uiPoll consuming kb_next and mouse_next, then region/hotkey consumers handle input. Keep desktop order. PSP samples once before UI dispatch, with a generation token to suppress a second pump, including nested polls (tools.c:586). MacSrc/Prefs.c:540–575,798–803 maps actions. GameSrc/movekeys.c:50,168,331 separates normal and cyber motion. mouselook.c:47–117 expects independent relative input and warps. Replace that capture path. SOURCE_INDEX.tsv locates remaining SDL, kb_, mouse_ and hotkey contacts including inactive code. No active SDL controller binding identified.

|Physical control|Gameplay|Menu, inventory or pointer UI|
|---|---|---|
|Nub|Forward/back and strafe, normalized|Move mouse, hover and drag|
|L / R|Turn left / right continuously|Optional scroll up / down on scrollable regions only|
|Cross|Jump via M_JUMP|Left mouse down/up, accept through target|
|Square|Attack down, held fire and release through input.c:1766,2333|Optional keyboard overlay in text fields|
|Triangle|Use once via existing targeting and use_object_in_3d path at input.c:1820,2142|Modifier for widgets requiring modified click|
|Select|Open inventory|Close inventory when topmost|
|Start|Main menu|Close top main menu when permitted|
|Circle tap|Reject active dismissible overlay, otherwise idle|Right mouse down/up. Tap rejects when unhandled, stops active mini-game|
|Circle held + Down / Up tap|One lower / higher stance via posture_hotkey_func (input.c:892)|No stance|
|Circle held + Left / Right held|Lean left / right until release|No lean|
|Down tap|Toggle mouselook|No toggle|
|Up tap|Flashlight via lantern hw_hotkey_callback 9|No toggle|
|Left tap|Previous weapon via cycle_weapons_func −1|No weapon|
|Right hold|Next weapon via cycle_weapons_func +1|No weapon|

Normal movement remains available with look off. Proposed look latch gives nub to relative yaw/pitch while on, L/R still turn. Down again restores movement. This sacrifices simultaneous nub movement and pitch. Test aiming while strafing before approving any additional chord. Route cyber and special hardware through existing contexts and pointer-accessible MFDs. Validate reload, logs, map, keypad and hardware selection without a keyboard.

## Deterministic state machine and conflicts

Use monotonic sample timestamps, proposed values pending device trials. Debounce edges after 12 ms stable, preserving original stable onset time. Tap duration <200 ms, hold ≥200 ms. Advance expired deadlines before release at equality. Single-shot right hold, no weapon repeat. Buffer samples between slow frames, ignore duplicate timestamps, cancel on overflow. Validate defaults with 30 deliberate taps and holds per tester on hardware, seek ≥95% intended recognition, zero duplicate events.

|Conflict|Resolution|
|---|---|
|Circle pending and direction|Reserve direction on simultaneous or Circle-first edge. Consume Circle immediately. Both must overlap through Circle hold qualification. Buffer a completed short stance tap until qualification while Circle remains down. Early Circle release cancels. Lean starts when both held 200 ms, clears when either lifts.|
|Direction first, late Circle|Cancel pending plain action and suppress chord until neutral. Already fired hold cannot fire again. Opposing directions or ambiguous D-pad diagonal cancel until released. L+R neutral.|
|Mode switch during fire or drag|Topmost modal owns input. Cancel gameplay holds, reset velocities and release captured buttons to old owner without committing clicks. Clear pending taps and suppress held controls until released, nub until recentered. Start wins over Select.|
|Circle right-click versus reject|Always route one right down/up pair to menu, track handled result including close. Only synthesize cancel on unhandled tap. In mini-game reserve right pair for stop handler, consume tap once. GameSrc/mfdgames.c:243–267 checks left down for GamesMenu. Extract its transition and notification. Lines 1439–1443 need modified left, supplied by Triangle+Cross.|
|Nested menu, cutscene or suspend|Push pointer owner on setup, options, inventory, MFD interaction, map, text or dialog focus. Pop on close and restore previous pointer/Look state after neutral. Suspend overrides all, cutscene accepts only permitted skip and menu actions. Never infer focus just from HUD visibility.|

Normalize calibrated axes about center, radial dead zone 0.18 with exit at 0.14, rescale remaining magnitude to unit circle. Cap elapsed integration steps at 50 ms and discard suspend gaps. Pointer speed 300 logical pixels/s times squared magnitude for fine motion, ×1.5 after 400 ms above 0.8. Accumulate fractions. Start centered then remember position per owner. Fit 320×200 into 480×272 at 1.36 scale with centered bars (round edges consistently). Clamp logical coordinates to [0,w−1] and [0,h−1] using actual canvas size. Use same inverse viewport for hit tests. Emit motion before clicks, capture drag through release. Scroll one step then repeat after 400 ms every 100 ms. On-screen character grid sends bounded supported characters, backspace and accept to focused text handler. Keyboard-only dialogs need a visible accept/cancel hit region.

Replay at 15/30/60 Hz and stalled dispatch with identical timestamped samples. Check 11/12 and 199/200/201 ms boundaries, reversed chords, drift and diagonal speed, lost samples, nested close while firing, hover, corner drag, right click and reject, save-name editing, modified mini-game click and stop. Verify every row in normal, cyber, pause, inventory and setup modes, with no world actions while modal.
