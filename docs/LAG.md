# Lag and loading pauses (milestone 6)

Measurements behind the smoothness work. Fixes that change behaviour go in `docs/FIXES.md`.

## The main loop's wait

The game's main loop (`$80:80AF`-`$80:80D3`) scans its 4 task slots until the NMI sets `$0098`. It writes
its slot counter `$0081` every pass, so the frame driver's quiescent-poll test takes it for work:
`SNESRECOMP_LAGSTAT` reports 46,605 of 47,445 fields "busy" on the fixed-input route, nearly all at
`$80:80B9`-`$80:80D1`. That is the wait, not lag. `GameInitialize` declares the range with
`snes_beam_frame_driver_set_native_pace_wait_pc`. Native Pace uses the declaration; LAGSTAT does not yet
(requested from snesrecomp), so LAGSTAT numbers for this game are not meaningful until then.

## Native Pace on the fixed-input route (47,445 fields, 2026-12-15)

| | Fields held | Cap hits | Lines not counted |
|---|---|---|---|
| Without the wait declared | 32,707 | 18 | 12,902.6 |
| With it | 75 | 18 | 5,486.4 |

The route covers boot, the title, the opening, Drogen, the world map, one battle, menus, a save, a reset and a
reload. The game barely lags on it: of the 75 held fields, 18 run to the cap and the rest end within a few lines.

All 18 cap hits are three loading gaps, each seen twice (after power-on and after the reset), all with the
screen black (brightness `$00B7` = 0 or forced blank):

| Fields | What loads |
|---|---|
| ~120-131 | First load after power-on, before the first logo fades in (frame 132) |
| ~797-826 | Between the logo fade-out and the title fade-in (map `$68` set at 805) |
| ~2,672-2,729 | After New Game: the bedroom and the prologue (maps 6, `$66`) |

Each takes 3-4 held fields of about 262 extra lines, so Native Pace shortens each by about 3 fields (50 ms).
The rest of each gap is the game's own pacing (fades step every 2 fields), not lag, and stays as it is.

Busy fields outside the scan loop (LAGSTAT PCs, top 4 per 60 fields) come from `$8A:DD5x-DD7x`,
`$82:8D1x-8D8x`, `$82:971x-980x` and `$80:90xx-92xx`; with the wait declared none of them led to a cap hit.

## Battles (segment `9_battles.lua`, 2026-12-15)

Ten won battles on the world map west of Drogen (1-3 enemies each, Ryu levelling from about 2; losses
retried), from the `8_menu` checkpoint, Native Pace on: 21,552 fields, 20 held, 0 cap hits, 122.6 lines not
counted. Seven holds were real late frames, 4 to 45 lines past the field end; the other 13 ended at
once in waits the driver recognised by itself. Early battles do not lag. Later areas (bigger enemy groups,
spell effects, party battles) are not reachable by the route yet.

## Playtest replay (52,256 fields, 2026-12-16)

The first stretch of a recorded playtest, replayed from power-on with Native Pace off and `SNESRECOMP_LAGSTAT`
on: boot, the prologue, Drogen and the first world map, until the player loaded a save state at field 52,256.
WRAM hashes match the recording once a second up to there.

- 622 fields ended busy, 129 of them with the NMI on.
- After the logos (field 1,000 on), 28 fields ended busy with the NMI on, at `$8A:DD6x`, `$82:8Dxx`,
  `$80:91xx`-`92xx` and `$82:89Cx` (the bedroom load at field 6,120). That's about two late frames a minute.

## Default: off

Native Pace stays off by default. The game barely lags in the areas measured so far (above, and 7 late frames in
ten early battles), so it would gain a few hundredths of a second per load. It also changes timing against the
console, which can move RNG and anything the game counts in frames. Revisit if later areas (large battles,
spell effects, late towns) show real slowdown. A player-facing switch would then have to come from snesrecomp,
which has none yet; for testing, `SNESRECOMP_NATIVE_PACE=1` turns it on.
