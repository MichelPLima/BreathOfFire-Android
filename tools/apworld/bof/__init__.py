"""Breath of Fire (SNES, USA) for Archipelago, played with the Breath of Fire recomp's built-in client.

Locations are the chests (trapped chests, drawers and pots too), hidden search spots and the Master Rod fishing spot
the game can give items from: 336 of them, listed in data.py (tools/apworld/gen_data.py made it from the game's own
tables; no ROM is needed to generate). The pool is their own items. Key items, story items and the Dragon gear the
Dragon Palace and the Agni fight need stay where the game put them, so every seed can be finished the way the game
was made: every location is reachable from the start, and the goal is defeating the Goddess."""
from __future__ import annotations

from typing import Any, ClassVar, Mapping

from BaseClasses import Item, ItemClassification, Location, Region, Tutorial
from worlds.AutoWorld import WebWorld, World

from . import data
from .options import BofOptions

GAME = "Breath of Fire"
BASE = 0xB0F0000
WORLD_VERSION = "0.2.0"
FILLER = "Herb"


def _category(word: int) -> int:
    return (word >> 12) & 3


def _is_gold(word: int) -> bool:
    return _category(word) == 0 and word & 0xFF < 8


# Stat potions and the rarer healing items are worth more than a Herb; gear is "useful", the rest filler.
_USEFUL_ITEMS = frozenset([0x010F, 0x011D, 0x0125, 0x0128, 0x0129, 0x012A, 0x0131, 0x0132, 0x0133, 0x0134, 0x0173])


def classification_of(word: int) -> ItemClassification:
    if _category(word) != 0 or word in _USEFUL_ITEMS:
        return ItemClassification.useful
    return ItemClassification.filler


ITEM_NAME_TO_ID: dict[str, int] = {name: BASE + word for word, name in data.ITEM_NAMES.items()}
WORD_OF: dict[str, int] = {name: word for word, name in data.ITEM_NAMES.items()}
LOCATION_NAME_TO_ID: dict[str, int] = {row[1]: row[0] for row in data.LOCATIONS}


def _item_groups() -> dict[str, set[str]]:
    groups: dict[str, set[str]] = {"Gold": set(), "Weapons": set(), "Armor": set(), "Items": set()}
    for word, name in data.ITEM_NAMES.items():
        groups["Gold" if _is_gold(word) else ("Items", "Weapons", "Armor")[_category(word)]].add(name)
    return groups


def _location_groups() -> dict[str, set[str]]:
    groups: dict[str, set[str]] = {}
    for row in data.LOCATIONS:
        groups.setdefault(row[1].split(" - ")[0], set()).add(row[1])
    return groups


class BofItem(Item):
    game = GAME


class BofLocation(Location):
    game = GAME


class BofWeb(WebWorld):
    theme = "grassFlowers"
    tutorials = [Tutorial(
        "Setup Guide", "Playing Breath of Fire in Archipelago with the Breath of Fire recomp's built-in client.",
        "English", "setup_en.md", "setup/en", ["Breath of Fire Recomp"])]


class BofWorld(World):
    """Ryu, the last of the Light Dragon clan, sets out to stop the Dark Dragon empire and the goddess behind it."""
    game = GAME
    web = BofWeb()
    options_dataclass = BofOptions
    options: BofOptions
    location_name_to_id = LOCATION_NAME_TO_ID
    item_name_to_id = ITEM_NAME_TO_ID
    item_name_groups = _item_groups()
    location_name_groups = _location_groups()
    origin_region_name = "Menu"
    required_client_version = (0, 6, 8)

    def create_regions(self) -> None:
        menu = Region("Menu", self.player, self.multiworld)
        allow = bool(self.options.progression_in_world)
        for loc_id, name, _kind, _flag, _map, _container, _word, missable in data.LOCATIONS:
            location = BofLocation(self.player, name, loc_id, menu)
            if not allow or missable:
                location.item_rule = lambda item: not item.advancement
            menu.locations.append(location)
        goal = BofLocation(self.player, "Goddess defeated", None, menu)
        goal.place_locked_item(BofItem("Victory", ItemClassification.progression, None, self.player))
        menu.locations.append(goal)
        self.multiworld.regions.append(menu)

    def create_item(self, name: str) -> BofItem:
        return BofItem(name, classification_of(WORD_OF[name]), self.item_name_to_id[name], self.player)

    def create_items(self) -> None:
        for row in data.LOCATIONS:
            self.multiworld.itempool.append(self.create_item(data.ITEM_NAMES[row[6]]))

    def set_rules(self) -> None:
        self.multiworld.completion_condition[self.player] = lambda state: state.has("Victory", self.player)

    def get_filler_item_name(self) -> str:
        return FILLER

    def fill_slot_data(self) -> Mapping[str, Any]:
        return {
            "world_version": WORLD_VERSION,
            "progression_in_world": bool(self.options.progression_in_world),
            "death_link": bool(self.options.death_link),
        }
