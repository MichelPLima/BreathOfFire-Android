# Archipelago

Breath of Fire can join an [Archipelago](https://archipelago.gg) multiworld room. The client is built into the
game (`src/bof_ap.c`, `src/bof_ap_net.c`); there is no emulator, script or patch to run. The world that
Archipelago generates with is `tools/apworld/bof`, shipped in every release as `archipelago\bof.apworld`.

The player's guide is [tools/apworld/bof/docs/setup_en.md](../tools/apworld/bof/docs/setup_en.md) (it is also the
guide Archipelago shows for the world). In short:

## The launcher's Archipelago page

The page opens with short setup steps for joining a room and for generating one. Each tool sits next to the rows
it uses and shows its result on its own card:
- **What to do next** checks every step (slot name, Archipelago installed, the world installed and up to date,
  player YAML saved, server and port, Archipelago on) and names the first one still to do.
- **Install Breath of Fire into Archipelago** and **Save player YAML** (see Generating and hosting).
- **Test connection** tries the server, port, slot name and password on the room without starting the game.

Rows: Archipelago on/off, Server, Port, Slot name, Password, DeathLink, and two that only go into the player
YAML: **Key items** (Shuffled or Vanilla) and **Other games' progression items in Breath of Fire** (On or Off).

## Joining a room

1. In the Companion's **Archipelago** page: turn it on, enter the server, port and slot name, and the room's
   password if it has one (stored encrypted for your Windows account, never shown again).
2. **Test connection** checks the server, slot and password and says what is wrong in plain words.
3. Start the game. It connects by itself, says so at the top of the screen, and reconnects if the link drops.
   Start a new game or load a save from that room: each room and slot keeps its own saves in
   `saves/ap/<room>-<slot>`, so your normal saves are never touched.

While Archipelago is on, the randomizer and RetroAchievements are off.

## Generating and hosting

1. **Install Breath of Fire into Archipelago** (Companion) copies `bof.apworld` into Archipelago's
   `custom_worlds`. **Save player YAML** writes your YAML into Archipelago's `Players` folder.
2. Generate as usual. **No ROM is needed**: the world carries a table of derived numbers (location ids, event
   flags, map ids, item ids) and its own English names, made from the ROM by `tools/apworld/gen_data.py`.
   Nothing from the ROM's text, graphics or code is in it, so anyone can generate, and archipelago.gg can host.
3. Host locally with Archipelago's Host, or upload the result to archipelago.gg.

Options (set on the launcher's Archipelago page; **Save player YAML** writes them): `key_items` (**Key items**:
`shuffled`, the default, or `vanilla`) puts the key items in the pool or leaves them in place;
`progression_in_world` (**Other games' progression items in Breath of Fire**, on by default) lets other games put
progression items in Breath of Fire; `death_link` (**DeathLink**) turns DeathLink on. The world in this release is
`bof.apworld` 0.3.0: whoever generates the room needs that version.

## What is in the pool

350 locations: every chest (trapped chests, drawers and pots too), hidden search spot and the four fishing spots,
named by place ("Drogen - Chief's House Chest", "Camlon Castle - 3F Trapped Chest 2"). The items are those
locations' own items, with their full English names ("Bronze Sword", "Wisdom Potion", "650 Gold").

With `key_items: shuffled` the pool includes the 14 key items whose own spot is a chest, hidden spot or fishing
spot: Iron Ore, Tablet, Ring Cave Key, Ring, Fife, Statue, Sphere, Maestro, Bolster, Rod 5, Pass and the Dragon
Sword, Helmet and Armor. Each gate was confirmed in the running game (the item is checked where the story needs
it, and without it the way stays shut). NPC gifts (KngKey, SkyKey, Cowl), trades (Saw, Icicle), party members and
story events stay where the game puts them and are events in the logic.

The regions follow the story in the order the game opens it: Camlon, Nanai, Winlan, Tantar, the Forest of Despair
(Iron Ore), Romero, Agua (Tablet), the Stone Robot, the Ring Cave (Ring Cave Key), Auria (Ring), Arad, Krypt (Fife),
Karn, the Dark Dragon ship, Gant, Ox, Nabal, Wisdon (Statue), the undersea volcano, Gust (Sphere), Tunlan (Maestro),
Mogu's dream (Bolster), the Spyre, Carmen and the Great Bird, Scande (Pass), the Pagoda and the Obelisk. The Spring
pond and the world-map fishing spots need Rod 5; the Dragon trial chests need the Dragon Sword (and Armor). The goal needs
Agni: the Ring, Dragon Sword, Dragon Armor and Dragon Helmet.

Places that close for good never hold a progression item (Nanai, the Stone Robot, the Dark Dragon ship, Mogu's and
Mote's dreams, the Pagoda, Scande, the Obelisk, Karma Tower and Tuntar's chests).

A key item that arrives before the story could have given it in its own place waits: a message says it "joins
your bag" at that point, and it is put in the bag when the story flag is set (Tablet: Romero purified; Ring and
Ring Cave Key: the Stone Robot moved; Fife: the Sandworm; Statue: Nabal; Sphere: the guildmaster's chests; Iron
Ore: Nina joins; Dragon Sword and Helmet: Nina grown; Dragon Armor: the weather restored). The held items are saved
with the save slot and in save states. If Zog's castle takes an unused SkyKey before the weather was restored, the
client gives it back, so the Spring pond stays reachable.

- Opening a container shows "You take ..." and gives nothing. One of your own items is named the game's way;
  another player's item (or gold) gets a short eight-letter name ("VitalPtn" for Vitality Potion), written into an
  unused weapon record for the length of the message, and a window at the top of the screen names it in full and
  who gets it.
- Every item, yours included, arrives from the server, one at a time while you are free to walk the field (not in a
  menu, message, battle or doorway), with a "Got ... from ..." window. A full bag holds them back until you make
  room. Gold goes straight to your purse (capped at 999,999).
- The goal is defeating the Goddess (the last phase, battle script `$33`).

The received-item count is kept with each save (`slotN.ap.json` beside the battery save, and inside every save
state). Loading an older save gives back what arrived after it, because its bag went back too.

## DeathLink

On in the player YAML (`death_link`), the Companion, or the in-game settings menu (**DEATHLINK**, under
ARCHIPELAGO). When the game connects, the room's `death_link` choice wins; the menu switches it for the session.

- A battle that ends with the whole party down sends one DeathLink ("<slot>'s party fell in battle").
- A DeathLink from someone else makes the party fall in battle: at once if a battle is on (a second into it),
  otherwise in the next battle, which the screen says. Every party battler gets 0 HP and the fallen mark, the state
  the game's own damage leaves, and the game ends the battle as a defeat its own way (back to the last dragon
  shrine). Nothing happens in the field, in a menu or while saving, so a save is never touched. That defeat does
  not send a DeathLink back.

## Testing (developers)

- World tests: from an Archipelago 0.6.8 source checkout with the world linked in as `worlds/bof`,
  `python -m pytest worlds/bof/test` (with `BOF_ROM=<rom>` the table is also checked against the ROM) and
  `python -m pytest test/general`.
- After a change to the location rules, run `python tools/apworld/gen_data.py --rom <rom>` and commit the new
  `tools/apworld/bof/data.py`. `cmake --build build --target apworld` (or `python tools/apworld/build_apworld.py`)
  packs `bof.apworld`.
- Local server: `python MultiServer.py <seed>.zip --host 127.0.0.1 --password <test>`; then run the game with
  `BOF_AP=on BOF_AP_HOST=127.0.0.1 BOF_AP_PORT=<port> BOF_AP_SLOT=<name> BOF_AP_PASSWORD=<test>`, and
  `BOF_AP_DEATHLINK=on|off` (these override `archipelago.ini`).
- `BOF_AP_GOAL_SCRIPT=hex` (tests only) treats another battle script as the goal (`0`: any won random battle).
- `rando_check <rom> --ap-locations` prints the location set the game finds (350, the key-item spots marked `key`);
  it matches the world's table.

## Connection and compression

The client speaks WebSocket with **permessage-deflate** (RFC 7692), the compression Archipelago's server asks for,
so the server no longer warns that the client "does not support compressed websocket connections". libcurl does
not offer WebSocket extensions, so libcurl only carries the connection (TCP, and TLS through Windows for `wss://`);
the handshake, the frames and the compression are in `src/bof_ws.c`, with zlib. The client offers
`permessage-deflate; client_max_window_bits` and takes whatever the server answers (Archipelago 0.6.8:
`server_max_window_bits=11; client_max_window_bits=11`). A server that declines compression gets a plain
connection. The game log says which: `[ap] connected to ws://... (compressed: ...)` or `(uncompressed: ...)`.

`tools/test/ws/` tests the transport alone against a local server (websockets 13.1, the version Archipelago
uses): build the `bof_ws_test` target, then run `python tools/test/ws/ws_test.py <bof_ws_test.exe>` with
Archipelago's Python. It covers Archipelago's settings, a server that refuses compression, no context takeover,
window sizes 9 and 12, a 6 MB message, a fragmented message, ping, both close directions and `wss://` with a
throwaway local certificate. `BOF_AP_NO_DEFLATE=1` (tests only) makes the game connect without offering
compression.

## Known limits

- NPC gifts (KngKey, SkyKey, Cowl), trades and shop slots are not in the pool.
