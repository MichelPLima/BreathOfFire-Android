# Archipelago

Breath of Fire can join an [Archipelago](https://archipelago.gg) multiworld room. The client is built into the
game (`src/bof_ap.c`, `src/bof_ap_net.c`); there is nothing else to run.

## Playing

1. In the Companion launcher's **Archipelago** page: turn it on, enter the server, port and slot name, and the
   room's password if it has one (stored encrypted for your Windows account, never shown again).
2. Start the game. It connects by itself, says so at the top of the screen, and reconnects if the link drops.
3. Start a new game or load a save from that room. Each room and slot keeps its own saves in
   `saves/ap/<room>-<slot>`, so your normal saves are never touched.

While Archipelago is on, the randomizer and RetroAchievements are off.

## What is in the pool

Every chest (trapped chests, drawers and pots too), hidden search spot and the four fishing spots that hold
Dragon gear: 339 locations on the USA ROM, read from your own ROM. Key items, story items, rods, bait and shop
stock stay where they are, so the game is finished the way it was made. Shops can still be shuffled locally
with the randomizer; Archipelago does not use them.

- Opening a container shows the item placed there (its real name if it is a Breath of Fire item, otherwise
  "Paper") and gives nothing: every item, yours included, arrives from the server.
- Items arrive one at a time while you are free to walk the field (not in a menu, message, battle or door).
  A full bag holds them back until you make room. Gold goes straight to your purse (capped at 999,999).
- The goal is defeating the Goddess (the last phase, battle script `$33`).

The received-item count is kept with each save (`slotN.ap.json` beside the battery save, and inside every save
state). Loading an older save gives back what arrived after it, because its bag went back too.

## Generating a seed

Copy `tools/apworld/bof` into Archipelago's `worlds` (or zip it as `bof.apworld` into `custom_worlds`), set
`bof_options.rom_file` in `host.yaml` to your ROM, and generate as usual. Item and location names are generic
("Chest 256", "Weapon 46") because no text from the ROM is shipped; the game shows its own names. Option
`progression_in_world` (off by default) lets other games put progression items in Breath of Fire.

## Testing (developers)

- World tests: from an Archipelago 0.6.8 source checkout with the world linked in, `python -m pytest worlds/bof/test`
  and `python -m pytest test/general`.
- Local server: `python MultiServer.py <seed>.zip --host 127.0.0.1 --password <test>`; then run the game with
  `BOF_AP=on BOF_AP_HOST=127.0.0.1 BOF_AP_SLOT=<name> BOF_AP_PASSWORD=<test>` (these override `archipelago.ini`).
- `BOF_AP_GOAL_SCRIPT=hex` (tests only) treats another battle script as the goal, to check the goal message
  without reaching the Goddess.
- `rando_check <rom> --ap-locations` prints the location set the game uses, to compare with `tools/apworld/bof/rom.py`.

## Known limits

- The WebSocket has no permessage-deflate (libcurl does not offer it). Archipelago 0.6.8 accepts that but warns
  the client "may stop working in the future".
- DeathLink, key items, NPC gifts and shop slots are not in Archipelago yet.
