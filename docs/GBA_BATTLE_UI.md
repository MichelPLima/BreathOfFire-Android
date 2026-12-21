# GBA battle UI: uses your own GBA ROM

An optional look for battles: the party's status panels from the **Game Boy Advance** release of
Breath of Fire (Capcom, 2001) along the bottom of the battle screen, one per front-row member, each
with the member's portrait, gold HP and AP numbers, and a red HP bar and a green AP bar. It is off by
default; with it off the game looks exactly as before.

## It needs your own GBA ROM

No GBA art comes with this port. The game reads the panels from **your own Breath of Fire (USA) GBA
ROM** each time it starts, in memory only: nothing is extracted to disk, copied or changed, and only
the ROM's path is saved (in `gba_rom.txt` beside the game).

The ROM is checked before anything is read from it:

| Check | Value |
|---|---|
| File (No-Intro name) | `Breath of Fire (USA).gba` |
| Size | 4,194,304 bytes |
| Header game code | `ABFE` |
| SHA-256 | `3289aec193497c86c3c769b42c1024a1d491d48f15b90fcb58910dca0a79647a` |

Only the USA ROM is accepted. The European ROM (code `ABFP`) is refused and the refusal says so. If
the file is missing or fails a check, the game quietly keeps the SNES look and logs one line.

## Turning it on

- **Companion:** Battles page, **GBA ROM (optional)**: choose the file, then press **Check GBA ROM**
  ("GBA ROM verified" or why it was refused). Then set **Battle UI** to GBA. Battle UI refuses GBA
  until a verified GBA ROM is set.
- **In the game:** Esc (or Select+L) opens the settings; **GBA ROM** (press A to choose the file) and
  **BATTLE UI** (SNES / GBA, dimmed until the GBA ROM is verified). It applies at once.

## What changes, and what does not

- Only the picture changes. Controls, menus, the command bar, messages and lists are the game's own,
  and they stay in front of the panels.
- While a member's commands are chosen, that member's panel shows at the left, where the game shows its
  box; while actions play, every front-row member has a panel.
- The numbers are the game's live ones, so they count down with its own HP drain. Values over 999
  (uncapped or Definitive play) use a fourth cell or a narrower five-digit form.
- A defeated member's portrait is dimmed, as on the GBA. A dragon form or a fusion keeps the member's
  own portrait.
- In widescreen the panels sit over the centred 4:3 battle, as the game's boxes do. Our enemy HP bars
  stay as they are.
- Saves, save states, replays, netplay, RetroAchievements and Archipelago are not affected.

Not yet: the GBA command window, header and message windows and the target reticle. They keep the SNES
look for now.

## Credit

The asset locations in the USA ROM were worked out with the help of
[Normmatt/bof](https://github.com/Normmatt/bof), the GBA disassembly (which targets the European ROM),
as a research reference. Breath of Fire is © Capcom.
