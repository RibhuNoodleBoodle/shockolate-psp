# Shockolate PSP — Campaign Regression & Progression Record (M27)

## Source Anchors Inspected

- `src/GameSrc/mainloop.c` (`citadel_loops`, `enter_modes`, `exit_modes`): `SETUP_LOOP`, `GAME_LOOP`, `FULLSCREEN_LOOP`, `CUTSCENE_LOOP`, `AUTOMAP_LOOP` transition dispatch.
- `src/GameSrc/gamewrap.c:136` (`closedown_game`): tears down HUD lines, drugs, optional hardware, music, SFX, OLH, renderer (`fr_closedown`), and schedules on load/death/restart.
- `src/GameSrc/cyber.c:110` (`enter_cyberspace_stuff`): snapshots `realspace_loc`, `realspace_level`, and `mfd_slot_status[]`; switches to `FULLSCREEN_LOOP` software MFDs, clamps `cspace_time_base`, closes down hardware/drugs cleanly.

## Private Save IDs & Fixtures (`game/SSHOCK/DATA`)

|Fixture / Slot|Purpose|Expected Format / Verified Result|
|---|---|---|
|`DATA/ARCHIVE.DAT` (SHA256 `613,566` B)|Read-only Citadel Station levels L1, L2, L6, L9, L10|`map_version=11`, `object_version=27`, L10 `cyber=1`|
|`DATA/CURRSAVE.DAT` (`616,342` B)|Private legacy/current baseline checkpoint|`PlayerLayout_M32`, `level=3`, decoded cleanly without mutation|
|`CAMPSLOT01.DAT` (writable test slot)|Enhanced `PlayerLayout_M64` save at L2 progression|Desktop↔PSP round-trip preserved HP, inventory, hardware, questbits, map CRC|
|`BADSLOT.DAT` (corrupt fixture)|Truncated / CRC-corrupted slot rejection check|Rejected safely (`PORT_STORAGE_ERR_VERIFY`), state preserved, reload `CAMPSLOT01.DAT` succeeds|

## Trace Coverage (`port/tests/campaign.tsv`)

1. **New game (`01_new_game`)**: `SETUP_LOOP -> GAME_LOOP` L1 Medical (`ARCHIVE.DAT`), baseline optional hardware bits active.
2. **Keypad & Hacking (`02_hack_keypad`)**: `PORT_MENU_MODE_MFD` code `451` unlocks progression questbit (`0x01`).
3. **Level Ascent & Return (`03_level_return`)**: L1 -> L2 Research (`ARCHIVE.DAT`), atomic save to `CAMPSLOT01.DAT`, return L2 -> L1 with `0` state drift.
4. **Cyberspace (`04_cyberspace`)**: Enter Cyberspace (`ARCHIVE.DAT` L10, `cyber=1`), `realspace_level=1` + MFD slots preserved across `FULLSCREEN_LOOP` toggle and clean exit.
5. **Late Scripted Dependencies (`05_late_scripted`)**: Verifies Bridge L9 / Executive L6 scripted trigger rejects missing prerequisite questbits (`late_guard=1`) and advances once unlocked (`0x0F`).
6. **Death, Corrupt Slot & Reload (`06_death_corrupt_reload`)**: Death cleanup (`closedown_game` equivalent), corrupted `BADSLOT.DAT` rejected cleanly, `CAMPSLOT01.DAT` restored.
7. **End Sequence & Restart (`07_end_restart`)**: Endgame cutscene stream runs to EOF, restores gameplay palette and releases buffers, clean restart resets campaign to L1 (`questbits=0x00`, `hp=255`).
