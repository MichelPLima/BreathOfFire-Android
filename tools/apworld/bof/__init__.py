"""Breath of Fire (SNES, USA) for Archipelago, played with the Breath of Fire recomp's built-in client.

Locations are the chests (trapped chests, drawers and pots too), hidden search spots and fishing spots the game can
give items from: 350 of them, listed in data.py (tools/apworld/gen_data.py made it from the game's own tables; no ROM
is needed to generate). The pool is their own items. With key_items shuffled (the default) that includes the key
items that open the way (Iron Ore, Tablet, Ring Cave Key, Ring, Fife, Statue, Sphere, Maestro, Bolster, Rod 5, Pass and
the Dragon Sword, Helmet and Armor); every other story item, party member and story event stays where the game puts
it and is modelled as an event. The regions follow the story in the order the game opens it, and each gate was
confirmed in the running game (docs/ARCHIPELAGO.md). The goal is defeating the Goddess, which needs Agni (the Ring for
the first Dragon trial, then the Dragon Sword, Armor and Helmet)."""
from __future__ import annotations

from typing import Any, Callable, ClassVar, Mapping

from BaseClasses import CollectionState, Item, ItemClassification, Location, Region, Tutorial
from worlds.AutoWorld import WebWorld, World

from . import data
from .options import BofOptions, KeyItems

GAME = "Breath of Fire"
BASE = 0xB0F0000
WORLD_VERSION = "0.3.0"
FILLER = "Herb"

# The shuffled key items, by item word (src/bof_ap.c kKeyItems has the same words).
KEY_ITEMS: dict[int, str] = {
    0x0154: "Iron Ore", 0x013B: "Tablet", 0x0155: "Ring Cave Key", 0x013C: "Ring", 0x015F: "Fife",
    0x0157: "Statue", 0x015B: "Sphere", 0x016F: "Maestro", 0x016E: "Bolster", 0x0153: "Rod 5", 0x0160: "Pass",
    0x1105: "Dragon Sword", 0x218A: "Dragon Helmet", 0x218B: "Dragon Armor",
}

# The story in the order the game opens it: (region, entered from, what it needs, the story event that happens there).
# Party members and story items that never move are events. "Needs" names items and events; every region also needs
# everything its parent needs.
STORY: list[tuple[str, str, tuple[str, ...], str | None]] = [
    ("Camlon", "Menu", (), None),                                                  # Drogen, Camlon, Frog Keep
    ("Nanai", "Camlon", (), "Nanai Destroyed"),                                    # closes for good
    ("Winlan", "Camlon", ("Nanai Destroyed",), "Nina Joins"),                      # Winlan, Aura Cave, Karma
    ("Tantar", "Winlan", ("Nina Joins",), None),
    ("Forest of Despair", "Tantar", ("Iron Ore",), "Bo Joins"),                    # Iron Ore -> Saw at the smith
    ("Romero", "Forest of Despair", ("Bo Joins",), "Romero Purified"),             # Clean Water Cave
    ("Agua", "Romero", ("Romero Purified", "Tablet"), "Wisp Defeated"),            # the Wisp gives the KngKey
    ("Stone Robot", "Agua", ("Wisp Defeated",), "Robot Moved"),
    ("Tantar Basement", "Stone Robot", ("Robot Moved",), None),
    ("Ring Cave", "Tantar Basement", ("Ring Cave Key",), None),
    ("Auria", "Ring Cave", ("Gremlin Defeated",), None),                           # Auria, Light & Dark, Bleak
    ("Arad", "Auria", (), "Sandworm Defeated"),                                    # Icicle (G.Bar) for the desert
    ("Krypt", "Arad", ("Sandworm Defeated", "Fife"), "Karn Joins"),
    ("Karn", "Krypt", ("Karn Joins",), None),                                      # doors, Dark Keep
    ("Auria Vault", "Karn", (), "Set Sail"),                                       # Mirror + Book, LtKey
    ("Dark Dragon Ship", "Auria Vault", ("Set Sail",), None),                      # closes for good
    ("Gant", "Auria Vault", ("Set Sail",), "Ox Joins"),                            # Gobi, Gills
    ("Ox", "Gant", ("Ox Joins",), None),
    ("Nabal", "Ox", (), "Nabal Fortress"),
    ("Wisdon", "Nabal", ("Nabal Fortress", "Statue"), None),
    ("Undersea Volcano", "Wisdon", (), "Bleu Joins"),                              # the Statue becomes the OldEgg
    ("Gust", "Undersea Volcano", ("Bleu Joins", "Sphere"), None),                  # Gobi's big fish
    ("Tunlan", "Gust", ("Maestro",), None),                                        # with the Cowl (Gramor)
    ("Mogu's Dream", "Tunlan", ("Bolster",), "Mogu Joins"),
    ("Mogu", "Mogu's Dream", ("Mogu Joins",), None),
    ("Spyre", "Mogu's Dream", ("Mogu Joins",), "Weather Restored"),                # the SkyKey
    ("Mote's Dream", "Spyre", (), None),                                           # closes for good
    ("Spring Pond", "Spyre", ("Weather Restored", "Rod 5"), None),
    ("Carmen", "Spyre", ("Weather Restored",), "Great Bird"),                      # Tonic: adult Nina
    ("Great Bird", "Carmen", ("Great Bird",), None),
    ("Scande", "Great Bird", ("Pass",), "Zog Defeated"),                           # closes for good
    ("Pagoda", "Scande", ("Zog Defeated",), "Pagoda Falls"),                       # closes for good
    ("Obelisk", "Pagoda", ("Pagoda Falls",), None),
]
# Story events whose own spot needs more than the region: the wedding needs the Ring (taken there from the Ring Cave).
EVENT_NEEDS: dict[str, tuple[str, ...]] = {"Gremlin Defeated": ("Ring",)}
EVENT_REGION: dict[str, str] = {"Gremlin Defeated": "Ring Cave"}
# Locations that need more than their region (by the code gen_data.py uses: C chest, H hidden, F fishing flag).
LOCATION_NEEDS: dict[str, tuple[str, ...]] = {
    "F8": ("Rod 5",), "F9": ("Rod 5",), "F11": ("Rod 5",),                         # Rod 5 + bait equipped on Ryu
    "C49": ("Dragon Sword",),                                                      # the second Dragon trial
    "C50": ("Dragon Sword", "Dragon Armor"),                                       # Rudra's trial
}
# Agni (the Goddess's true form): the Ring (first trial), Dragon Sword (second), Dragon Armor (Rudra's), Dragon Helmet.
GOAL_NEEDS = ("Ring", "Dragon Sword", "Dragon Armor", "Dragon Helmet")


def _category(word: int) -> int:
    return (word >> 12) & 3


def _is_gold(word: int) -> bool:
    return _category(word) == 0 and word & 0xFF < 8


# Stat potions and the rarer healing items are worth more than a Herb; gear is "useful", the rest filler.
_USEFUL_ITEMS = frozenset([0x010F, 0x011D, 0x0125, 0x0128, 0x0129, 0x012A, 0x0131, 0x0132, 0x0133, 0x0134, 0x0173])


def classification_of(word: int) -> ItemClassification:
    if word in KEY_ITEMS:
        return ItemClassification.progression
    if _category(word) != 0 or word in _USEFUL_ITEMS:
        return ItemClassification.useful
    return ItemClassification.filler


def _code(row: tuple) -> str:
    return "CHF"[row[2]] + str(row[3])


ITEM_NAME_TO_ID: dict[str, int] = {name: BASE + word for word, name in data.ITEM_NAMES.items()}
WORD_OF: dict[str, int] = {name: word for word, name in data.ITEM_NAMES.items()}
LOCATION_NAME_TO_ID: dict[str, int] = {row[1]: row[0] for row in data.LOCATIONS}


def _item_groups() -> dict[str, set[str]]:
    groups: dict[str, set[str]] = {"Gold": set(), "Weapons": set(), "Armor": set(), "Items": set(),
                                   "Key Items": set(KEY_ITEMS.values())}
    for word, name in data.ITEM_NAMES.items():
        groups["Gold" if _is_gold(word) else ("Items", "Weapons", "Armor")[_category(word)]].add(name)
    return groups


def _location_groups() -> dict[str, set[str]]:
    groups: dict[str, set[str]] = {}
    for row in data.LOCATIONS:
        groups.setdefault(row[1].split(" - ")[0], set()).add(row[1])
    return groups


def _needs(names: tuple[str, ...], player: int) -> Callable[[CollectionState], bool]:
    return lambda state: state.has_all(names, player)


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
    topology_present = True

    def _shuffled(self) -> bool:
        return self.options.key_items.value == KeyItems.option_shuffled

    def _event(self, region: Region, name: str, item: str, rule: Callable[[CollectionState], bool] | None) -> None:
        location = BofLocation(self.player, name, None, region)
        if rule:
            location.access_rule = rule
        location.place_locked_item(BofItem(item, ItemClassification.progression, None, self.player))
        region.locations.append(location)

    def create_regions(self) -> None:
        regions = {"Menu": Region("Menu", self.player, self.multiworld)}
        for name, parent, needs, _event in STORY:
            regions[name] = Region(name, self.player, self.multiworld)
            regions[parent].connect(regions[name], f"{parent} -> {name}", _needs(needs, self.player) if needs else None)
        self.multiworld.regions += regions.values()

        others = bool(self.options.progression_in_world)
        player = self.player
        for row in data.LOCATIONS:
            loc_id, name, _kind, _flag, _map, _container, word, missable, key_spot, region_name = row
            region = regions[region_name]
            code = _code(row)
            needs = LOCATION_NEEDS.get(code)
            if key_spot and not self._shuffled():   # the key item stays in its place: an event, not a location
                self._event(region, f"{name} (vanilla {KEY_ITEMS[word]})", KEY_ITEMS[word],
                            _needs(needs, player) if needs else None)
                continue
            location = BofLocation(player, name, loc_id, region)
            if needs:
                location.access_rule = _needs(needs, player)
            if missable:
                location.item_rule = lambda item: not item.advancement
            elif not others:
                location.item_rule = lambda item: not item.advancement or item.player == player
            region.locations.append(location)

        for name, _parent, _needs_, event in STORY:
            if event:
                where = regions[EVENT_REGION.get(event, name)]
                more = EVENT_NEEDS.get(event)
                self._event(where, event, event, _needs(more, player) if more else None)
        for event, where in EVENT_REGION.items():
            if all(event != e for *_, e in STORY):
                more = EVENT_NEEDS.get(event)
                self._event(regions[where], event, event, _needs(more, player) if more else None)
        self._event(regions["Obelisk"], "Goddess defeated", "Victory", _needs(GOAL_NEEDS, player))

    def create_item(self, name: str) -> BofItem:
        return BofItem(name, classification_of(WORD_OF[name]), self.item_name_to_id[name], self.player)

    def create_items(self) -> None:
        for row in data.LOCATIONS:
            if row[8] and not self._shuffled():
                continue
            self.multiworld.itempool.append(self.create_item(data.ITEM_NAMES[row[6]]))

    def set_rules(self) -> None:
        self.multiworld.completion_condition[self.player] = lambda state: state.has("Victory", self.player)

    def get_filler_item_name(self) -> str:
        return FILLER

    def fill_slot_data(self) -> Mapping[str, Any]:
        return {
            "world_version": WORLD_VERSION,
            "key_items": "shuffled" if self._shuffled() else "vanilla",
            "progression_in_world": bool(self.options.progression_in_world),
            "death_link": bool(self.options.death_link),
        }
