"""Breath of Fire (SNES, USA) for Archipelago, played with the Breath of Fire recomp's built-in client.

Locations are every chest (trapped chests and drawers too), hidden spot and Dragon-gear fishing spot the
recomp's randomizer can move, read from the player's ROM at generation (set its path in host.yaml,
bof_options.rom_file). The item pool is those locations' own items. Key items stay in place, so the game is
always beatable the way it was made: every location is in sphere 0 and the goal is defeating the Goddess."""
from __future__ import annotations

import os
from typing import Any, ClassVar, Mapping

import settings
import Utils
from BaseClasses import Item, ItemClassification, Location, Region, Tutorial
from worlds.AutoWorld import WebWorld, World

from . import names
from .options import BofOptions
from .rom import RomError, eligible, locate

GAME = "Breath of Fire"


class BofSettings(settings.Group):
    class RomFile(settings.UserFilePath):
        """Your Breath of Fire (USA) ROM. It is only read, to find the game's locations."""
        description = "Breath of Fire (USA) ROM"
        required = False

    rom_file: RomFile = RomFile("Breath of Fire (USA).sfc")


class BofItem(Item):
    game = GAME


class BofLocation(Location):
    game = GAME


class BofWeb(WebWorld):
    tutorials = [Tutorial(
        "Setup Guide", "Playing Breath of Fire in Archipelago with the recomp's built-in client.",
        "English", "setup_en.md", "setup/en", ["Breath of Fire Recomp"])]


class BofWorld(World):
    """Ryu, the last of the Light Dragons, sets out to stop the Dark Dragon empire."""
    game = GAME
    web = BofWeb()
    options_dataclass = BofOptions
    options: BofOptions
    settings: ClassVar[BofSettings]
    settings_key = "bof_options"
    location_name_to_id = names.LOCATION_NAME_TO_ID
    item_name_to_id = names.ITEM_NAME_TO_ID
    origin_region_name = "Menu"

    _rom_locs: ClassVar[list | None] = None

    @classmethod
    def _read_rom(cls) -> list:
        if cls._rom_locs is None:
            path = str(settings.get_settings().bof_options.rom_file)
            if not os.path.exists(path):
                path = Utils.user_path(path)
            if not os.path.isfile(path):
                raise FileNotFoundError(f"Breath of Fire: set bof_options.rom_file in host.yaml (not found: {path})")
            with open(path, "rb") as f:
                cls._rom_locs = [loc for loc in locate(f.read()) if eligible(loc)]
        return cls._rom_locs

    def generate_early(self) -> None:
        try:
            self.locs = self._read_rom()
        except RomError as e:
            raise Exception(f"Breath of Fire: this does not look like the USA ROM ({e})") from e

    def create_regions(self) -> None:
        menu = Region("Menu", self.player, self.multiworld)
        allow = bool(self.options.progression_in_world)
        for loc in self.locs:
            name = names.location_name(loc.kind, loc.flag)
            location = BofLocation(self.player, name, names.location_id(loc.kind, loc.flag), menu)
            if not allow:
                location.item_rule = lambda item: not item.advancement
            menu.locations.append(location)
        goal = BofLocation(self.player, "Goddess defeated", None, menu)
        goal.place_locked_item(BofItem("Victory", ItemClassification.progression, None, self.player))
        menu.locations.append(goal)
        self.multiworld.regions.append(menu)

    def create_item(self, name: str) -> BofItem:
        word = names.WORD_OF[name]
        cls = ItemClassification.filler if names.is_filler_word(word) else ItemClassification.useful
        return BofItem(name, cls, self.item_name_to_id[name], self.player)

    def create_items(self) -> None:
        for loc in self.locs:
            self.multiworld.itempool.append(self.create_item(names.item_name(loc.vanilla)))

    def set_rules(self) -> None:
        self.multiworld.completion_condition[self.player] = lambda state: state.has("Victory", self.player)

    def get_filler_item_name(self) -> str:
        return names.item_name(0x0108)   # Herb

    def fill_slot_data(self) -> Mapping[str, Any]:
        return {"world_version": "0.1.0", "progression_in_world": bool(self.options.progression_in_world)}
