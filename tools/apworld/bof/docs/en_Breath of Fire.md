# Breath of Fire

## Where is the options page?

The options are in your player YAML (see the setup guide). The Breath of Fire Companion's Archipelago page writes
one for you.

## What is randomized?

The items in 350 places: every chest (trapped chests, drawers and pots too), every hidden search spot, and the
four fishing spots. Locations are named by place, for example "Drogen - Chief's House Chest" or
"Camlon Castle - 3F Trapped Chest 2".

With `key_items: shuffled` (the default) the key items found in those places are in the pool too: Iron Ore, Tablet,
Ring Cave Key, Ring, Fife, Statue, Sphere, Maestro, Bolster, Rod 5, Pass, and the Dragon Sword, Helmet and Armor.
The logic follows the story, so every seed can be finished. A key item that arrives before the story reaches its
place waits and joins your bag at that point. NPC gifts, trades, party members and shop stock stay where the game
puts them. `key_items: vanilla` leaves the key items in place.

## What is the goal?

Defeat the Goddess. That needs the Ring, the Dragon Sword, the Dragon Armor and the Dragon Helmet.

## Can other games' progression items be in Breath of Fire?

Yes, with `progression_in_world` on (the default); the logic knows how far into the story each location is.
Places that close for good during the story (Nanai, the Stone Robot, the Dark Dragon ship, the dreams, the Pagoda,
Scande, the Obelisk, Karma Tower and Tuntar's chests) never hold one.

## What does another world's item look like?

The container says "You take ..." with a short name (the game's names have eight letters), and gives nothing.
A window at the top of the screen names the item in full and who gets it. Every item of yours, including the ones
you find yourself, comes from the server and arrives while you walk the field.

## DeathLink

With `death_link` on: when your party falls in battle, everyone with DeathLink falls too. When someone else
falls, your party falls in battle, at once if you are fighting, otherwise in your next battle.
