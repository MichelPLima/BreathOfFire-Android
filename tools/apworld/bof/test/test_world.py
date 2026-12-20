import importlib.util
import os
import unittest

from BaseClasses import Item, ItemClassification

from . import BofTestBase
from .. import BASE, data


class TestLocations(BofTestBase):
    def test_ids_and_names(self) -> None:
        locs = [loc for loc in self.multiworld.get_locations(self.player) if loc.address is not None]
        self.assertEqual(len(locs), len(data.LOCATIONS))
        self.assertEqual(len({loc.name for loc in locs}), len(locs))
        for loc_id, name, kind, flag, *_ in data.LOCATIONS:
            self.assertEqual(loc_id, BASE + (kind << 12) + flag)
            self.assertIn(" - ", name)
            self.assertNotRegex(name, r"Chest \d{3}|Hidden spot \d")
        for flag in (7, 9, 11):   # the Dragon gear the goal needs stays in the game's own place
            self.assertNotIn(BASE + (2 << 12) + flag, [row[0] for row in data.LOCATIONS])

    def test_pool_matches_locations(self) -> None:
        items = [i for i in self.multiworld.itempool if i.player == self.player]
        self.assertEqual(len(items), len(data.LOCATIONS))
        self.assertFalse(any(i.advancement for i in items))
        for i in items:
            self.assertNotRegex(i.name, r"^(Item|Weapon|Armour|Gold bag) [0-9A-F]+$")

    def test_goal_is_reachable(self) -> None:
        self.assertBeatable(True)


class TestNoProgressionByDefault(BofTestBase):
    def test_locations_refuse_progression(self) -> None:
        prog = Item("Victory", ItemClassification.progression, None, self.player)
        for loc in self.multiworld.get_locations(self.player):
            if loc.address is not None:
                self.assertFalse(loc.item_rule(prog))


class TestProgressionAllowed(BofTestBase):
    options = {"progression_in_world": True, "death_link": True}

    def test_missable_refuse_progression(self) -> None:
        prog = Item("Victory", ItemClassification.progression, None, self.player)
        missable = {row[1] for row in data.LOCATIONS if row[7]}
        self.assertGreater(len(missable), 40)
        for loc in self.multiworld.get_locations(self.player):
            if loc.address is not None:
                self.assertEqual(loc.item_rule(prog), loc.name not in missable, loc.name)

    def test_slot_data(self) -> None:
        slot = self.world.fill_slot_data()
        self.assertTrue(slot["death_link"])
        self.assertTrue(slot["progression_in_world"])


class TestDataMatchesRom(unittest.TestCase):
    """With BOF_ROM set and the world linked from the repository, data.py must be what gen_data.py makes from it."""

    def test_regenerated_table_is_identical(self) -> None:
        rom = os.environ.get("BOF_ROM")
        gen = os.path.join(os.path.dirname(os.path.dirname(os.path.realpath(os.path.dirname(__file__)))), "gen_data.py")
        if not rom or not os.path.isfile(rom) or not os.path.isfile(gen):
            self.skipTest("set BOF_ROM and run from the repository's tools/apworld/bof")
        spec = importlib.util.spec_from_file_location("bof_gen_data", gen)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        r = mod.Rom(open(rom, "rb").read())
        got = sorted(BASE + (l["kind"] << 12) + l["flag"] for l in mod.locate(r) if mod.eligible(l))
        self.assertEqual(got, [row[0] for row in data.LOCATIONS])
