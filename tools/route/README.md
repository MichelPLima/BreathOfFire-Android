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

Full route: `route_m3.txt` (power-on to the field menu, 47,445 frames, about 2.5 minutes unpaced).
Checkpoint dumps and expected values: `cp_hall` map 05; `cp_chest` map 1BE, gold 300, $5420 = 01;
`cp_saved` and `cp_loaded` map 19, gold 300; `cp_battle` and `cp_menu` map 00, gold 310. 0 dispatch misses.

The old segments chain (`seg_hall` includes `seg_down2` ... `seg_name`); the newer ones do not.
These are fixed-frame scripts: the encounter in `seg_battle` depends on exact timing and must be
recalibrated whenever timing changes. A memory-driven Lua version is the replacement (see `lua/`).

## Memory-driven route (Lua bridge) — preferred

`lua/` drives the same route through the toolkit's Lua bridge (`snesrecomp/docs/LUA_TCP.md`). Every wait
is on game memory with a frame cap, every segment ends with a PASS/FAIL check, so later timing changes
(lag fixes, Native Pace) do not break it. Needs a separate test build:

    cmake -S . -B build-lua -G Ninja -DCMAKE_BUILD_TYPE=Release -DSNESRECOMP_ENABLE_LUA=ON <toolchain flags>
    python tools/route/lua/luaroute.py --exe build-lua/BreathOfFireSNESRecomp.exe --rom <rom> --data <dir> \
        --checkpoints <dir> tools/route/lua/0a_newgame.lua 0b_house.lua 1_sara.lua ... 8_menu.lua

`bof.lua` holds the helpers. From power-on: `0a_newgame` (title, name "Ryu", message speed Fast, Save1),
`0b_house` (prologue, wake-up, fire scene, down to the chief's house), `1_sara` (stone scene), chest,
town, shrine save, console reset + load Save1, world map, a won battle (losses return to the shrine and
it retries), field menu. About 34,600 frames, ~95 s. Start mid-route with `--state` and any segment's
checkpoint. `--checkpoints` saves a state after each passing segment; the run ends with a clean quit
(exit code 0), so the battery save is written.

The plain `seg_*` scripts above are the older fixed-timing route. They leave message speed on Norm:
on the options screen Left only moves the cursor, and A selects.

Memory used (USA ROM): `$1001` 4 during story scenes, 0 while a room fades in, 2 otherwise;
`$0C89` in battle; `$0C8A` field menu open; `$0F01` battle input state (8 command bar, 2 end of turn,
waits for A); `$0F04` command cursor (0 Fight, 2 RUN; remembered between battles); `$0F60` enemy count;
`$011F` 1 on the new-game/save list, 3 name entry, 0 the options screen after it, 4 file menu; title
screen is map 68; `$0E40` 1 once the letter grid is open (A on the portrait); `$500A` message speed
(1 Norm, 2 Fast); `$1040` hero name (210 153 149 = "Ryu"). Movement is free, not tile-locked, and NPCs
can stand in the way: `walk_until` only fails after 300 frames without moving. The fire scene's second
box opens ~300 frames after the first closes, with Ryu looking free in between. The map id changes about 30
frames before the room loads. Ryu arrives on the world map standing on Drogen's tile.

`9_battles.lua` (optional, after `8_menu`): fights encounters west of Drogen until ten are won, retrying after a loss. About 20,000 frames; used for lag measurement (`docs/LAG.md`).
