# Languages

English is the game's own language and the default. Other languages come from fan translations the player
already has: nothing translated ships with this project.

## For players

1. Put the translation's `.ips` file in the `languages` folder beside the executable. Don't rename it, and
   don't patch your ROM: the game applies it in memory each time it starts, and your ROM file is never changed.
2. Pick the language in the in-game settings (Escape, or Select+L on a pad): GAME, then LANGUAGE. It takes
   effect the next time the game starts. The choice is kept in `language.txt` in the data folder; the
   `BOF_LANG=<code>` environment variable overrides it for one run.
3. Each language keeps its own battery save and save states: English in `saves/`, the others in
   `saves/<code>/`. A translation stores names in its own letter codes, so saves are never shared.
4. RetroAchievements are for the English game. In another language they're off for that session, and the
   settings menu says why.

| Code | Language | Translation | Patch |
|---|---|---|---|
| `en` | English | the game itself | none |
| `pt-BR` | Portuguese (Brazil) | Hexagon Traducoes, v1.1 | `Breath of Fire (U) [T+Bra11_Hexagon].ips` |
| `es` | Spanish | Vegetal Translations, v1.3 | `vegbof.ips` |
| `fr` | French | Terminus Traduction, pre-final | `BofFr.ips` |
| `it` | Italian, everything translated | Clomax, v1.0 A | `Breath of Fire (U) [!] - A.ips` |
| `it-b` | Italian, item/spell/enemy names in English | Clomax, v1.0 B | `Breath of Fire (U) [!] - B.ips` |
| `de` | German | snes-projects.de, v1.10 | `Breath of Fire (U) [T+Ger1.10_snes-projects.de].ups` (from the zip; the optional dash patch is not used) |

A patch is recognised by what it produces, not by its file name. If the wanted language's patch is missing
or is a different version, the game says so in its log and plays in English.

What each translation keeps in English here, because the translation did it with new code rather than data:

- Spanish: the redrawn Yes/No, Run and End buttons.
- French: the added intro screen before the title.
- Italian: the translated title graphics.

## How it works (src/bof_lang.c)

At start-up, during the title's initialization and before the console reset:

1. The patch is applied to a private copy of the USA ROM. Spanish was made against a ROM with a 512-byte copier
   header; the loader adds and strips one. The result must match the pinned SHA-256 of the correctly patched
   image.
2. Every changed byte is copied into the loaded image, except the ones listed for that language: the internal
   header, and code. Code changes were found with `tools/i18n/patch_scan.py`, which marks a change as code when
   it touches an instruction the recompiler decoded, and checked by hand where the code never ran in our
   coverage (French's reset hook, Italian's graphics-loader calls).
3. French and Italian also fill the 2 MB expansion ($B0-$BF). The loaded 1.5 MB image is already padded to
   2 MB in memory, so the expansion is copied there.
4. Where a translation repoints the text engine with a different immediate operand (text banks, the message
   split, French's menu-label addresses), the instruction is declared `mod_operand` in `recomp/bank00.cfg`,
   `bank03.cfg` and `bank07.cfg`. The loader sets it to the value found in the patched image, so the routine
   stays compiled. Under region-paced timing these instructions run on the interpreter; English is unchanged
   (WRAM identical every frame, native share the same).
5. Italian moves the pointer table and the dictionary through long addresses, which cannot be switched. Those
   instructions stay stock, and `relocate_it` rebuilds both tables where the stock code reads them.
6. German is different: it replaces the text engine with its own variable-width font code at `$B0:8000` and up,
   reached through jumps patched into the stock text routines, and it needs a 3 MB cartridge. The host's
   `prepare_rom` hook grows the image to 3 MB (zero-filled) before the cartridge is built, every changed byte is
   taken (header aside), and the touched routines run on the interpreter. UPS is read by the loader itself; the
   engine reads IPS and BPS.
7. The engine then reselects native code against the loaded image. Any language moves the same 526 compiled
   bodies to the interpreter: they were generated with a whole-image dependency (25 because an exit fact
   could not be re-certified, the rest through them). On the Lua route native share of time goes from 81.96%
   (English) to 81.10-81.12%. German invalidates 990 bodies and its own text code is never compiled, so it runs
   at 66.8% native; its text routine `$B0:80AD` is half of the interpreted work. That costs no speed in
   practice (about 880 frames a second unpaced, like English), and compiling it would mean putting the
   translators' code in this repository, which is theirs to distribute, not ours.

## Verification (2026-12-15)

The Lua route (new game to the field menu, with a battle, a save and a reload) passes in every language,
German included. The
name-entry segment knows the Spanish letter grid and French's letter codes. Screens from the opening were
checked by eye in each language: dialogue, accented letters and the file menu render correctly.

Changing the language in the settings menu was checked headlessly (`SNESRECOMP_SETTINGS_SCRIPT`): the row
shows the running language, marks a different choice NEXT LAUNCH, and writes `language.txt`. The route's save
and reload went to `saves/fr/save.srm` in French and `saves/save.srm` in English.

## Not done yet

- A language choice in the launcher (milestone 8, with the launcher itself).
- German's own text code runs on the interpreter (see above).
