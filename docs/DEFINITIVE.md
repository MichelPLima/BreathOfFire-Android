# Definitive Edition switches

The Breath of Fire Definitive Edition fan hack (version 4.1) changed some of the game's rules. This port
reimplements a few of those rules on the original game as separate switches. You never need the hack or its patch.

- Every switch starts **off**. With all of them off, the game plays exactly as the original.
- None of them uses the hack's text: dialogue, place names and character names stay as they are. Item, gear and
  enemy names have their own switch (`de_names.txt`, see the launcher).
- None of them changes the save format. Saves move freely between on and off.
- Each switch has a row in the Companion launcher (group **Gameplay**) and in the in-game settings menu (Esc), and
  takes effect at once.

Addresses are SNES `bank:address` in the USA ROM (1.0). The code is in `src/bof_definitive.c` and
`src/bof_defx.c`. Each hook checks the exact ROM bytes it was written against when the game is generated
(`expect_bytes` in `recomp/*.cfg`).

## Definitive field changes (`de_field.txt`, "DEFINITIVE FIELD CHANGES")

On changes six small things in the field.

- **Warp to Prima.** The Warp list shows the towns you have visited. Each town sets a flag when you enter it
  (`$80:D450`, list `$81:90B9`). The list's sixteenth entry is Romero House Basement, which sets a flag that no
  menu shows.
  - With the switch on, entering Prima sets that flag instead.
  - The Warp menu gets a sixth row with Prima in it (`$87:CE3B`, `$87:C7F3`).
  - Picking Prima takes you to Prima's Dragon Shrine.
  - The field guide's list of places includes Prima too.
  - **Old saves:** a save that has already visited Romero House Basement has the flag set, so Prima shows in the
    list at once. This is accepted, and the help text says so.
- **Warp underwater.** The spell normally works only on the world map (`$87:C9D2`). With the switch on, it also
  works on the Ocean Floor.
- **Woods.** Karn leading the party can normally walk through woods only as Shin (`$8F:EB14`). With the switch on,
  any fusion that has Bo in it can: Shin, Doof and Puka.
  - The hack's readme says the same, but its code also lets Debo through. Debo is Gobi and Ox, with no Bo, so
    that part is treated as a bug and left out.
- **Underwater ripple.** Prima and the Ocean Floor ripple like water (`$8B:F96A`). With the switch on, Arad and
  Prima's buildings ripple too.
- **Camlon exit.** Ten pieces of rubble (object type `$59`, records `$8A:B20E`-`$8A:B23B`) block the middle of
  Camlon castle's ground floor until the story clears them.
  - With the switch on, the first event flag set after a certain moment also sets object flag `$59`, which
    clears the rubble. That moment is when exactly Sara's stone scene, the frog's defeat and the intro chest are
    done (byte `$5484` = `$92`). After the frog you can then walk straight out.
- **Scande shortcut.** After Nina rejoins as an adult (flag `$1D`), the D.Heart and B.Parts normally need a trip
  back to Scande. With the switch on, a check runs whenever an event flag is set (`$80:CE25`): if the G.Bar has
  been traded for the Icicle and nothing after it is done, it also marks the broken elevator as examined and Jade
  as asked. You can then get both parts without going back.

## Karn fusion order (`de_fusion.txt`, "KARN FUSION ORDER")

**Definitive** swaps Karn's first two fusions. The first one he learns is Debo (Karn, Ox and Gobi), and the
second is Shin (Karn, Bo and Gobi). Each fusion keeps its own name, looks, members and abilities, in the field
and in battle.

The fusion number in `$7E:5030` stays the same. Everything that looks a fusion up by that number switches
together:
- the names (`$8B:97BD`, `$8B:97CC`);
- the members each fusion takes in battle (`$81:EFF6`);
- the battle tables `$81:F05B`, `$81:F063` (sprite), `$81:F0CE`, `$81:F0D5` and `$81:F0F7`;
- the field palettes (`$81:F40E`) and sprite sets (`$81:F43F`);
- the event scripts' fusion masks (`$81:F821`), which the hack forgot;
- Shin's and Debo's field actions (`$87:8C38`, `$87:A630`, `$84:FF79`; the hack missed the last one);
- `$87:CA79`;
- which followers hide (`$8A:E262`, `$8A:E272`);
- which members the field check needs (`$8A:E2B0`);
- the woods test.

The AP costs and the levels at which fusions are learned stay with the order.

The hack also moves the fused party's battle positions (`$81:F083`-`$81:F091`). Those are new numbers, not a
swap, so they are left as they are.

Change this setting while Karn is not fused.

## Continue after the ending (`de_ngplus.txt`, "CONTINUE AFTER THE ENDING")

The ending's last step (`$85:FD94`, cutscene `$1C` state `$0E`) normally goes to the title screen. With the switch
on, it puts you in Drogen instead (map `$01`, `$0E88`,`$C4BC`) with your party, levels, items and gold. You can
walk, fight and save as usual. Nothing is saved for you.

As in the hack, the switch also:
- sets the event flags `$40`-`$47` to `$7B`;
- sets flags `$C6`, `$C9` and `$CA`;
- brings back every member who was away from the party.

It differs from the hack in three ways:
- The hack *toggles* flags `$C6`, `$C9` and `$CA`. Here they are set.
- The hack's cleanup loop runs one party block past the end of the party. Here it covers the party only. It also
  clears the leader's scene offset (`+$83`), which the ending leaves set; otherwise the leader cannot move.
- The hack gives Ryu a "Kaiser" form by setting a bit (`$1049` bit 6) that its own battle code reads. In the
  original game that bit is a status effect, so it is not set.

**Stats:** the playtime statistics keep counting the same game, because no new game starts. A new game is only
counted when the title screen clears the game block.

## New choices of existing options

- **Shared EXP** (`shared_exp.txt`) has three choices:
  - **Off:** the original.
  - **Whole amount:** every member gets the whole amount.
  - **Definitive pool** (`pool`): after each battle, every member, reserve included, ends with the party's highest
    EXP plus this battle's share. The game then applies level-ups in its own way (`$83:D124`, `$83:D181`).
- **Party rotate** (`party_rotate.txt`) has three choices:
  - **Off:** the original.
  - **Start** (`on`): Start rotates the party.
  - **L and R** (`lr`), as in the hack and the GBA version: R rotates forward and L rotates back. Those two
    buttons then no longer open their menu pages. Your button setup is never rewritten.

## Left out

These are features of the hack that nobody could locate in its code or data, so they are not reimplemented:
- Ryu's choice of three weapons
- weapons from dig spots
- torches
- the desert tiles

The hack's dialogue is left out on purpose. So are its balance, element, spell, gear, shop, chest and flea-market
changes, which belong to a separate switch.
