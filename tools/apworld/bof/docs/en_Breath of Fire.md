# Breath of Fire

## Where is the options page?

The options are in your player YAML (see the setup guide). The Breath of Fire Companion's Archipelago page writes
one for you.

## What is randomized?

The items in 336 places: every chest (trapped chests, drawers and pots too), every hidden search spot, and the
Master Rod fishing spot. Locations are named by place, for example "Drogen - Chief's House Chest" or
"Camlon Castle - 3F Trapped Chest 2".

Key items, story items, rods, bait, shop stock and the Dragon gear the Dragon Palace and the Agni fight need
(DragonSD, DragonHT, DragonAR) stay where the game puts them, so every seed is finished the way the game was made.

## What is the goal?

Defeat the Goddess.

## Can other games' progression items be in Breath of Fire?

Only with `progression_in_world` on (off by default). Every location counts as reachable from the start, so such
an item can sit deep in the late game. Places that close for good during the story (Nanai, the Stone Robot, the
Dark Dragon ship, the dreams, the Pagoda, Scande, the Obelisk, and to be safe Camlon castle, Karma Tower and
Tuntar's chests) never hold one.

## What does another world's item look like?

The container says "You take ..." with a short name (the game's names have eight letters), and gives nothing.
A window at the top of the screen names the item in full and who gets it. Every item of yours, including the ones
you find yourself, comes from the server and arrives while you walk the field.

## DeathLink

With `death_link` on: when your party falls in battle, everyone with DeathLink falls too. When someone else
falls, your party falls in battle, at once if you are fighting, otherwise in your next battle.
