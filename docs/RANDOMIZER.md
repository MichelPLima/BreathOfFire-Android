# Randomizer (v1: safe shuffle)

Turn it on in the Companion launcher's **Randomizer** page. It shuffles the items in chests,
drawers and pots, trapped chests and hidden search spots (and, as an option, the four secret
fishing spots that hold Dragon gear). Key items, story items, rods, bait and the Tonic
ingredients never move, so every seed can be finished exactly like the original game.

| Row | randomizer.ini key | Values |
|---|---|---|
| Randomizer | `Enabled` | `off` / `on` |
| Seed | `Seed` | any text, 64 printable characters at most |
| Next start | `NewSeed` | `keep` / `new` (the game picks a seed, writes it in `Seed` and sets `keep`) |
| Preset | `Preset` | `standard` (chests, traps, hidden spots), `chests`, `everything` (adds fishing), `custom` |
| Hidden / Fishing / Trapped (Custom) | `Hidden`, `Fishing`, `Traps` | `on` / `off` |

The file is `randomizer.ini` in the game's data folder, section `[Randomizer]`. The launcher
writes it; nobody needs to edit it by hand.

## Same seed, same game

The placement depends only on the seed text, the three location options and the generator
version (`BOFRANDO/1`): 64-bit FNV-1a of `BOFRANDO/1|seed=<text>|hidden=h|fishing=f|traps=t`,
SplitMix64 for the folder hash and the PCG32 state, then a Fisher-Yates shuffle of the
eligible locations' items (details in `src/bof_rando_gen.c`). Two computers with the same
seed and options get the same game.

## Saves and the spoiler

Each seed has its own folder, `saves/rando/<hash>/` (under `saves/<language>/` with a
translation): its battery save, save states, `seed.json` (seed, options and the full
placement) and `spoiler.txt`. When `seed.json` is already there it is loaded, not generated
again. Achievements are off in a randomized game.

## How it works

Nothing is written into the ROM, on disk or in memory. Every location is read from your ROM
when the game starts. Two `mod_hook`s give the placed item where the game has just read a
chest's ($87:940F) or hidden spot's ($87:A2B1) item word, and the fishing items are
`mod_operand` sites, so every routine stays compiled.

## Self-test

`cmake --build build --target bof_rando_check`, then
`build/bof_rando_check <rom> [seeds]` checks 10,000 seeds per preset: no item duplicated or
lost, no key item moved, no gold bag at a fishing spot, and the same placement twice.
