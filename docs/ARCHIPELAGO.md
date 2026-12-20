# Archipelago

Breath of Fire can join an [Archipelago](https://archipelago.gg) multiworld room. The client is built into the
game (`src/bof_ap.c`, `src/bof_ap_net.c`); there is no emulator, script or patch to run. The world that
Archipelago generates with is `tools/apworld/bof`, shipped in every release as `archipelago\bof.apworld`.

The player's guide is [tools/apworld/bof/docs/setup_en.md](../tools/apworld/bof/docs/setup_en.md) (it is also the
guide Archipelago shows for the world). In short:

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

Options: `progression_in_world` (off by default) lets other games put progression items in Breath of Fire;
`death_link` turns DeathLink on.

## What is in the pool

336 locations: every chest (trapped chests, drawers and pots too), hidden search spot and the Master Rod fishing
spot, named by place ("Drogen - Chief's House Chest", "Camlon Castle - 3F Trapped Chest 2"). The items are those
locations' own items, with their full English names ("Bronze Sword", "Wisdom Potion", "650 Gold").

Key items, story items, rods, bait, shop stock and the three Dragon fishing spots (DragonSD, DragonHT, DragonAR,
which the Dragon Palace and the Agni fight need) stay where they are. The world has no region logic: every
location counts as reachable from the start, and nothing Breath of Fire needs is ever elsewhere, so every seed can
be finished. With `progression_in_world` on, another game's progression item may wait until late in the story;
places that close for good never hold one (Nanai, the Stone Robot, the Dark Dragon ship, Mogu's and Mote's dreams,
the Pagoda, Scande, the Obelisk, and to be safe Camlon castle, Karma Tower and Tuntar's chests).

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
- `rando_check <rom> --ap-locations` prints the location set the game finds (339: the room's 336 plus the three
  Dragon fishing spots, which stay the game's own unless a room made by an older world lists them).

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

- No region logic yet, so key items, NPC gifts, shop slots and the Dragon gear are not in the pool.
