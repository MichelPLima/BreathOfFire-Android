# Scripted test route (work in progress)

Input-script segments for the headless route: new game, name entry, opening scene, first house.
`exp.py` expands the macros (`inc`, `tap`, `hold`, `go <dir> <tiles>`, `talk`, `talkd`) into the engine's
`--script` commands; `sheet.py` turns `dump` output into contact sheets with the player position.

Known memory used by the macros (USA ROM): player X `$7E:0C94`, Y `$7E:0C96` (16-bit pixels, 16 per tile),
map id `$7E:0C8E` (16-bit), dialogue box open `$7E:0E28`, gold `$7E:5020` (16-bit).
Story flags used as checks: `$7E:5420` bit 0 and `$7E:5480` bit 3 = intro 300 GP chest opened.

Ordinary conversations advance with B (`talk`); scene dialogue advances with A only.

Runs start from save states (`savestate N` at the end of a segment, `--load-state` for the next) so
nothing replays from power-on. Checkpoint 1 = end of `seg_hall`.

Order: `seg_name`, `seg_intro`, `seg_room`, `seg_fire`, `seg_fire2`, `seg_down`, `seg_down2`, `seg_hall`
(checkpoint 1), `seg_sara`, `seg_scene`, `seg_chest`, `seg_town`, `seg_save`, `seg_load`.

Status: reaches the opened 300 GP chest, walks through ruined Drogen to the Dragon Shrine (map 19),
saves at the Dragon Lord (66 SRAM bytes change), resets and loads Save1 back into the shrine with gold
and flags intact. Save-state slots run 1-9 (a higher slot number writes the quick-save file instead).
