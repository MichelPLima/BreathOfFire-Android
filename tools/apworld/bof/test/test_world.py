from . import BofTestBase
from .. import names
from ..rom import KIND_CHEST, KIND_FISH, KIND_HIDDEN


class TestLocations(BofTestBase):
    def test_every_location_has_its_family_id(self) -> None:
        locs = self.multiworld.get_locations(self.player)
        real = [loc for loc in locs if loc.address is not None]
        self.assertGreater(len(real), 300)
        for loc in real:
            kind, flag = (loc.address - names.BASE) >> 12, (loc.address - names.BASE) & 0xFFF
            self.assertIn(kind, (KIND_CHEST, KIND_HIDDEN, KIND_FISH))
            self.assertEqual(names.location_name(kind, flag), loc.name)
            if kind == KIND_CHEST:
                self.assertLess(flag, 62 * 8)
            elif kind == KIND_HIDDEN:
                self.assertLess(flag, 256)
            else:
                self.assertIn(flag, (7, 8, 9, 11))

    def test_pool_matches_locations(self) -> None:
        items = [i for i in self.multiworld.itempool if i.player == self.player]
        real = [loc for loc in self.multiworld.get_locations(self.player) if loc.address is not None]
        self.assertEqual(len(items), len(real))
        self.assertFalse(any(i.advancement for i in items))

    def test_goal_is_reachable(self) -> None:
        self.assertBeatable(True)


class TestNoProgressionByDefault(BofTestBase):
    def test_locations_refuse_progression(self) -> None:
        from BaseClasses import Item, ItemClassification
        loc = next(l for l in self.multiworld.get_locations(self.player) if l.address is not None)
        prog = Item("Victory", ItemClassification.progression, None, self.player)
        self.assertFalse(loc.item_rule(prog))
