# Scripted test route (work in progress)

Input-script segments for the headless route: new game, name entry, opening scene, first house.
`exp.py` expands the macros (`inc`, `tap`, `hold`, `go <dir> <tiles>`, `talk`, `talkd`) into the engine's
`--script` commands; `sheet.py` turns `dump` output into contact sheets with the player position.

Known memory used by the macros (USA ROM): player X `$7E:0C94`, Y `$7E:0C96` (16-bit pixels, 16 per tile),
map id `$7E:0C8E`, dialogue box open `$7E:0E28`.

Status: `seg_hall.txt` reaches the downstairs hall of the first house with all villagers talkable.
The trigger for the next story scene is not found yet.
