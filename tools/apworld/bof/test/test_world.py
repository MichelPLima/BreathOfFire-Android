import importlib.util
import os
import unittest

from BaseClasses import CollectionState, Item, ItemClassification

from . import BofTestBase
from .. import BASE, KEY_ITEMS, data


def _name(code: str) -> str:
    kind = "CHF".index(code[0])
    flag = int(code[1:])
    return next(row[1] for row in data.LOCATIONS if row[2] == kind and row[3] == flag)


def pool_state(test: BofTestBase, without: tuple[str, ...]) -> CollectionState:
    """A fresh state holding every pool item but `without`, with the story events the game would reach swept in
    (events are collected only where their region can be reached)."""
    state = CollectionState(test.multiworld)
    for item in test.multiworld.itempool:
        if item.player == test.player and item.name not in without:
            state.collect(item, True)
    state.sweep_for_advancements()
    return state


class TestLocations(BofTestBase):
    def test_ids_and_names(self) -> None:
        locs = [loc for loc in self.multiworld.get_locations(self.player) if loc.address is not None]
        self.assertEqual(len(locs), len(data.LOCATIONS))
        self.assertEqual(len({loc.name for loc in locs}), len(locs))
        for loc_id, name, kind, flag, *_ in data.LOCATIONS:
            self.assertEqual(loc_id, BASE + (kind << 12) + flag)
            self.assertIn(" - ", name)
            self.assertNotRegex(name, r"Chest \d{3}|Hidden spot \d")

    def test_pool_matches_locations(self) -> None:
        items = [i for i in self.multiworld.itempool if i.player == self.player]
        self.assertEqual(len(items), len(data.LOCATIONS))
        self.assertEqual(sorted(i.name for i in items if i.advancement), sorted(KEY_ITEMS.values()))
        for i in items:
            self.assertNotRegex(i.name, r"^(Item|Weapon|Armour|Gold bag) [0-9A-F]+$")

    def test_every_key_spot_is_a_location(self) -> None:
        keys = [row for row in data.LOCATIONS if row[8]]
        self.assertEqual(sorted(KEY_ITEMS[row[6]] for row in keys), sorted(KEY_ITEMS.values()))
        for row in keys:
            self.assertFalse(row[7], f"{row[1]}: a key item's own spot must not close")

    def test_all_items_beat_the_game(self) -> None:
        state = pool_state(self, ())
        self.assertTrue(self.multiworld.can_beat_game(state))
        for loc in self.multiworld.get_locations(self.player):
            self.assertTrue(loc.can_reach(state), loc.name)

    def test_nothing_beats_nothing(self) -> None:
        state = CollectionState(self.multiworld)
        state.sweep_for_advancements()
        self.assertFalse(self.multiworld.can_beat_game(state))
        self.assertTrue(self.multiworld.get_location(_name("C256"), self.player).can_reach(state))


class TestGates(BofTestBase):
    """Each shuffled key item is needed exactly where the game tests it (docs/ARCHIPELAGO.md, 'Gates')."""

    def check(self, item: str, needs_it: list[str], free: list[str]) -> None:
        loc = lambda name: self.multiworld.get_location(name, self.player)
        without = pool_state(self, (item,))
        for name in needs_it:
            self.assertFalse(loc(name).can_reach(without), f"{name} without {item}")
        for name in free:
            self.assertTrue(loc(name).can_reach(without), f"{name} should not need {item}")
        with_it = pool_state(self, ())
        for name in needs_it:
            self.assertTrue(loc(name).can_reach(with_it), f"{name} with {item}")

    def test_iron_ore(self) -> None:
        self.check("Iron Ore", [_name("C72"), _name("C136")], [_name("C71"), _name("C416")])

    def test_tablet(self) -> None:
        self.check("Tablet", [_name("C192"), _name("H8"), _name("C488")], [_name("C136"), _name("C186")])

    def test_ring_cave_key(self) -> None:
        self.check("Ring Cave Key", [_name("C265"), _name("C184")], [_name("C488"), _name("C489")])

    def test_ring(self) -> None:
        self.check("Ring", [_name("C48"), _name("C80"), _name("C473")], [_name("C265"), _name("C264")])

    def test_fife(self) -> None:
        self.check("Fife", [_name("C320"), _name("C104")], [_name("C473"), _name("C296")])

    def test_statue(self) -> None:
        self.check("Statue", [_name("C352"), _name("C481")], [_name("H0"), _name("C340")])

    def test_sphere(self) -> None:
        self.check("Sphere", [_name("H1"), _name("C387")], [_name("C481"), _name("C344")])

    def test_maestro(self) -> None:
        self.check("Maestro", [_name("C172"), _name("H9")], [_name("H1"), _name("C99")])

    def test_bolster(self) -> None:
        self.check("Bolster", [_name("C380"), _name("C82")], [_name("C172"), _name("H9")])

    def test_rod5(self) -> None:
        self.check("Rod 5", [_name("F7"), _name("F8"), _name("F9"), _name("F11")], [_name("H9"), _name("C82")])

    def test_pass(self) -> None:
        self.check("Pass", [_name("C359"), _name("C409"), _name("C412")], [_name("H11"), _name("C424")])

    def test_dragon_gear(self) -> None:
        self.check("Dragon Sword", [_name("C49"), _name("C50")], [_name("C48"), _name("F9")])
        self.check("Dragon Armor", [_name("C50")], [_name("C49"), _name("F7")])

    def test_goal_needs_agni(self) -> None:
        for item in KEY_ITEMS.values():
            if item == "Rod 5":   # only the fishing spots need it
                self.assertTrue(self.multiworld.can_beat_game(pool_state(self, (item,))))
                continue
            self.assertFalse(self.multiworld.can_beat_game(pool_state(self, (item,))), f"goal without {item}")
        self.assertTrue(self.multiworld.can_beat_game(pool_state(self, ())))


class TestMissable(BofTestBase):
    def test_missable_refuse_progression(self) -> None:
        prog = Item("Victory", ItemClassification.progression, None, self.player + 1)
        own = Item("Tablet", ItemClassification.progression, None, self.player)
        missable = {row[1] for row in data.LOCATIONS if row[7]}
        self.assertGreater(len(missable), 60)
        for loc in self.multiworld.get_locations(self.player):
            if loc.address is not None:
                self.assertEqual(loc.item_rule(prog), loc.name not in missable, loc.name)
                self.assertEqual(loc.item_rule(own), loc.name not in missable, loc.name)


class TestNoOtherProgression(BofTestBase):
    options = {"progression_in_world": False}

    def test_only_own_progression(self) -> None:
        other = Item("Victory", ItemClassification.progression, None, self.player + 1)
        own = Item("Tablet", ItemClassification.progression, None, self.player)
        missable = {row[1] for row in data.LOCATIONS if row[7]}
        for loc in self.multiworld.get_locations(self.player):
            if loc.address is not None:
                self.assertFalse(loc.item_rule(other), loc.name)
                self.assertEqual(loc.item_rule(own), loc.name not in missable, loc.name)


class TestVanillaKeyItems(BofTestBase):
    options = {"key_items": "vanilla", "death_link": True}

    def test_key_spots_are_not_locations(self) -> None:
        ids = {loc.address for loc in self.multiworld.get_locations(self.player) if loc.address is not None}
        self.assertEqual(ids, {row[0] for row in data.LOCATIONS if not row[8]})
        items = [i for i in self.multiworld.itempool if i.player == self.player]
        self.assertEqual(len(items), len(ids))
        self.assertFalse(any(i.advancement for i in items))

    def test_beatable_with_vanilla_keys(self) -> None:
        self.assertTrue(self.multiworld.can_beat_game(pool_state(self, ())))
        state = CollectionState(self.multiworld)
        state.sweep_for_advancements()
        self.assertTrue(self.multiworld.can_beat_game(state))   # nothing from the pool is needed

    def test_slot_data(self) -> None:
        slot = self.world.fill_slot_data()
        self.assertEqual(slot["key_items"], "vanilla")
        self.assertTrue(slot["death_link"])
        self.assertEqual(slot["world_version"], "0.3.0")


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
