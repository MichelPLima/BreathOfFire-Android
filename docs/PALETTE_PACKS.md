# Palette packs

A palette pack recolours characters and enemies (or anything else drawn with the SNES palettes) in the
picture only. The game, its RAM, its colour memory as the game sees it, saves, save states, rewind,
run-ahead, netplay and achievements are never changed. No pack ships with the game: packs are made by
people, by hand. Please do not make packs with image generators.

## Using a pack

1. Put the pack's `.txt` file in the `packs` folder beside the game (create the folder if it is not there;
   with `--data-dir`, in that folder's `packs`).
2. Pick it in the Companion launcher (**Display > Palette pack**) or in the in-game settings
   (Esc, **PALETTE PACK**). The in-game choice applies at once; the list of packs is read when the game starts.

The choice is kept in `palette_pack.txt` beside the game: `off`, or the pack's file name without `.txt`.

## How it works

The SNES keeps its colours in 16 palettes of 16 colours each (colour memory, CGRAM). Palettes 0-7 are used by
the backgrounds, 8-15 by sprites (characters, enemies, effects). A pack line names one palette by its
**slot** (0-15) and a **hash** of the 16 colours the game put there. While the game's picture is drawn, every
line whose slot holds exactly those 16 colours at that moment is drawn with the pack's colours instead. The
same slot holds other palettes in other scenes, and those are left alone because their hash differs. A pack
may have several lines for one slot (one per original palette).

After each line of the picture the game's colours are put back, and after the frame the colour memory is
exactly what the game left there.

## Format

Plain text, one entry per line. Blank lines and lines starting with `#` are ignored. `name:` and `author:`
lines are free text for people.

```
slot <0-15> <hash, 8 hex digits> <16 colours>
```

Each colour is a SNES colour word, 4 hex digits from `0000` to `7FFF` (bits 0-4 red, 5-9 green, 10-14 blue,
each 0-31), or `-` to keep the game's own colour. Colour 0 of a sprite palette is transparent.

The hash is FNV-1a (32-bit) over the 16 original colours as 32 bytes, each colour low byte first with bit 15
clear: start with `2166136261`, and for each byte `h = (h XOR byte) * 16777619` (mod 2^32).

## Finding slots and hashes

In the in-game settings, **SAVE PALETTES** (under PALETTE PACK) writes every palette on screen at that moment
to `packs/palettes-<frame>.txt`, one commented line per slot with its hash and colours. Copy the line of the
palette you want, remove the `#`, and change the colours. Files named `palettes-*.txt` are never listed as packs.

## Example

Ryu on the world map is drawn with sprite slot 8. This pack gives him green hair and a purple cape and keeps
every other colour:

```
# Green Ryu
name: Green Ryu
author: your name
slot 8 D10D6741  -    -    -    -    1AE0 1240 0DA0 -    5C1C 4C10 3008 -    -    -    -    -
```

Colours 4-6 are his hair, 8-10 his cape; the `-` entries keep the game's own colours.

## Limits

- Up to 512 lines a pack and 23 packs in the folder.
- A palette the game changes on every line (a fade, a colour-cycling effect) changes its hash too, so it
  is recoloured only while it matches.
- Checked on the world map at the normal renderer (Ryu, sprite slot 8). HD Mode 7 and smooth-motion in-between pictures
  have not been checked with a pack yet.
