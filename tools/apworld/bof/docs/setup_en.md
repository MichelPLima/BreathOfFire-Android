# Breath of Fire: Archipelago setup

Breath of Fire is played in Archipelago with the **Breath of Fire recomp**, a native PC version of the SNES game
built from your own Breath of Fire (USA) cartridge dump. The Archipelago client is built into the game: there is no
emulator, no Lua script, no patch file and nothing else to run.

## What you need

- The Breath of Fire recomp release (it includes the **Breath of Fire Companion** launcher and this world, as
  `archipelago\bof.apworld` in the game folder).
- Your own Breath of Fire (USA) ROM, set up once in the Companion.
- [Archipelago](https://github.com/ArchipelagoMW/Archipelago/releases) 0.6.8 or newer, only if you generate a
  game yourself. Players joining someone else's room do not need it.

## Joining a room

1. Open the Companion and go to its **Archipelago** page.
2. Turn **Archipelago** on and fill in **Server** and **Port** (from the room page, for example
   `archipelago.gg` and `38281`), your **Slot name** (exactly as in your player YAML) and the room's
   **Password** if it has one. The password is stored encrypted for your Windows account.
3. Press **Test connection**. It tells you in plain words whether the room accepts that slot and password.
4. Press **Play**. The game connects by itself, says so at the top of the screen, and reconnects if the link
   drops. Start a new game, or load a save from that room: each room keeps its own saves.

## Making your player YAML

On the same page, press **Save player YAML**. It writes `<Slot name>.yaml` into Archipelago's `Players` folder
with your slot name and your key items, progression and DeathLink choices. You can also write one by hand:

```yaml
name: YourName
game: Breath of Fire
requires:
  version: 0.6.8
Breath of Fire:
  key_items: shuffled
  progression_in_world: 'true'
  death_link: 'false'
```

## Generating and hosting

1. In the Companion, press **Install Breath of Fire into Archipelago**. It copies `bof.apworld` into
   Archipelago's `custom_worlds` folder. (By hand: copy `archipelago\bof.apworld` from the game folder there.)
2. Put everyone's YAML files in Archipelago's `Players` folder and run **Generate** from the Archipelago
   launcher. No ROM is needed to generate: the world carries its own table of locations.
3. Host the result as usual: upload it at archipelago.gg (**Host Game**), or run Archipelago's **Host** locally.

If an older version of this world left a `bof_options` section with a `rom_file` in your `host.yaml`, you can
delete it: the world no longer reads a ROM.

## While playing

- A chest, drawer, pot, hidden spot or fishing spot that holds another player's item says
  "You take ..." with a short name, and a window at the top of the screen names the item in full and who gets it.
- Your items, including the ones you find yourself, arrive one at a time while you are free to walk the field
  (not in a menu, message, battle or doorway). A full bag holds them until you make room.
- **DeathLink** (if on): when your party falls in battle, everyone else with DeathLink falls too. When someone
  else falls, your party falls in battle: at once if you are fighting, otherwise in your next battle. A defeat
  sends you back to the last dragon shrine as usual. You can switch DeathLink in the in-game settings menu.
- The goal is defeating the Goddess.
