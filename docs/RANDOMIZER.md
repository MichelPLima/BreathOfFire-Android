# Randomizer (v2: safe shuffle and shops)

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
| Shops | `Shops` | `off` / `on`, with any preset |

The file is `randomizer.ini` in the game's data folder, section `[Randomizer]`. The launcher
writes it; nobody needs to edit it by hand.

## Same seed, same game

The placement depends only on the seed text, the three location options and the generator
version (`BOFRANDO/1`): 64-bit FNV-1a of `BOFRANDO/1|seed=<text>|hidden=h|fishing=f|traps=t`
(plus `|shops=1` when shops are on, so seeds made without shops keep their folder and placement),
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

**Shops.** The 36 shop lists are 8 one-byte ids each at the pointers in `$A7:F900` (shops 0-17
sell items; 18-35 sell equipment, an id below `$60` a weapon, else armour). With Shops on, the
ids are shuffled among the shops of the same kind, from their own PCG32 stream: key items (rods,
bait, G.Bar) and list ends stay, and no shop sells one id twice. The game reads a list in two
places, both `LDA $A7:0000,X`: the list window (`$87:F633`) and the bought item (`$87:F74F`).
The `mod_hook`s sit on the instruction after each read (`$87:F637`, and the branch at `$87:F753`
so item and equipment shops both pass) and replace the id. Prices are each item's own. The
shop notes (compare, items owned) read the same shuffled stock. Checked in game: Winlan's item
shop listed and sold the shuffled Cure at 2000G; Winlan's weapon shop sold the shuffled Dagger.

## Self-test

`cmake --build build --target bof_rando_check`, then
`build/bof_rando_check <rom> [seeds]` checks 10,000 seeds per preset: no item duplicated or
lost, no key item moved, no gold bag at a fishing spot, and the same placement twice; and for
shops, the stock of each kind kept, nothing fixed moved, and no shop with a repeat.
