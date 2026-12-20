"""Writes tools/apworld/bof/data.py, the Archipelago world's location and item table, from your own Breath of Fire
(USA) ROM:

    python tools/apworld/gen_data.py --rom "Breath of Fire (USA).sfc"

The table holds derived numbers only (location ids, event-flag numbers, map ids, the item id each location holds in the
original game) and names written here, so the world generates without a ROM. Nothing from the ROM's text, graphics
or code is copied. The game (src/bof_ap.c) finds the same locations in the player's ROM with the same rules
(src/bof_rando_gen.c, BofRandoLocate / BofRandoEligible), and the world's unit tests check the table against a ROM when
BOF_ROM is set.

Locations (ids 0xB0F0000 + kind << 12 + flag; kind 0 chest, 1 hidden spot, 2 fishing spot):
  Chests      $8A:A000 + map*2 -> list; flag byte, then 6-byte entries x, y (low nibble = container), item word.
  Hidden      $8C:D800 + map*2 -> list; 6-byte records x|category, y, id|flag<<8, bit 15 of x = last.
  Fishing     the four LDX #word instructions at $87:A4ED/A4FF/A516/A53A (event flags 7, 8, 9, 0x0B).
A list is shared by several maps; each location goes to the map with the door ($A7:AA00) nearest to it, which is the
room it stands in. Names are "<Area> - <Room> <Container>", numbered when a room has several of the same.

Key items: the chests and hidden spots that hold one of the KEY_LOCATIONS' items (Iron Ore, Tablet, Ring Cave Key,
Ring, Fife, Statue, Sphere, Maestro, Bolster, Rod 5, Pass) and the fishing spots of the Dragon Sword, Helmet and Armor
are locations too, marked "key": they are Archipelago's only when the player's key_items option shuffles them. Every
other key, story or quest item stays where the game put it (the world models it as an event), and so does anything but
quantity one.

Each location also carries the region of the world's logic it stands in (REGION_OF, from a study of the game's story
order; docs/ARCHIPELAGO.md lists the gates and how each was confirmed in the running game)."""
from __future__ import annotations

import argparse
import os
import pprint
import sys

BASE = 0xB0F0000
KIND_CHEST, KIND_HIDDEN, KIND_FISH = 0, 1, 2

# Category-0 item ids that never move (src/bof_rando_gen.c kKeyIds).
KEY_IDS = frozenset([
    0x13, 0x14, 0x15, 0x16, 0x17, 0x1E, 0x2C, 0x2E, 0x2F,
    0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x42, 0x43, 0x44, 0x45, 0x46,
    0x4F, 0x50, 0x51, 0x52, 0x53,
    0x54, 0x55, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F,
    0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F,
    0x70, 0x71, 0x72, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79,
])
FISH = ((0x87A4ED, 0x07), (0x87A4FF, 0x08), (0x87A516, 0x09), (0x87A53A, 0x0B))
# The key items that can be shuffled, by the location that holds them in the original game (C chest, H hidden spot,
# F fishing spot): each gates a place in the logic, was confirmed in the running game to block without it and open with
# it, and is a plain bag test that never needs the original spot's own script. src/bof_ap.c has the same list.
KEY_LOCATIONS = frozenset(["C71", "C136", "C265", "C473", "C481", "C488", "C172", "H0", "H1", "H9", "H11",
                           "F7", "F9", "F11"])

# ---------------------------------------------------------------------------------------------------------------
# Names. Areas use the game's own place names where it has one (its place list: Drogen, Nanai, Winlan, ...).

ROOMS: dict[int, tuple[str, str]] = {
    0x000: ("World Map", ""),
    0x006: ("Drogen", "Chief's House 2F"),
    0x007: ("Auria", "Pub Back Room"),
    0x00A: ("Bleak", "Dancer's House Back Room"),
    0x00D: ("Camlon Castle", "1F"),
    0x00E: ("Camlon Castle", "3F"),
    0x00F: ("Camlon Castle", "Throne Room"),
    0x012: ("Camlon Castle", "2F"),
    0x01E: ("Romero", "Inn"),
    0x01F: ("Nanai", "Inn"),
    0x02D: ("Tantar", "Chief's House Basement"),
    0x036: ("Karma Forest", ""),
    0x03B: ("Nanai", "House"),
    0x041: ("Nanai", "House"),
    0x045: ("Camlon", "House"),
    0x046: ("Camlon", "House"),
    0x047: ("Camlon", "House"),
    0x04B: ("Camlon", "House 2F"),
    0x04C: ("Camlon", "Inn"),
    0x04D: ("Romero", "Chief's House 2F"),
    0x054: ("Aura Cave", "2F"),
    0x056: ("Forest of Despair", ""),
    0x05B: ("Tuntar", "Chief's House 2F"),
    0x05C: ("Tuntar", "Inn"),
    0x062: ("Tantar", "Chief's House 2F"),
    0x063: ("Tantar", "Inn"),
    0x06D: ("Winlan Castle", "Basement"),
    0x06E: ("Winlan Castle", "1F"),
    0x075: ("Tunlan Castle", "Basement"),
    0x07B: ("Karma Tower", "Basement"),
    0x07C: ("Karma Tower", "1F"),
    0x07D: ("Karma Tower", "2F"),
    0x07E: ("Karma Tower", "3F"),
    0x07F: ("Karma Tower", "Wizard's Lab"),
    0x081: ("Karma Tower", "4F"),
    0x085: ("Winlan", "Shack"),
    0x08A: ("Agua", "Outside"),
    0x08B: ("Gaia Temple", "1F"),
    0x090: ("Gaia Temple", "2F"),
    0x095: ("Ring Cave", "Approach"),
    0x097: ("Clean Water Cave", "1F"),
    0x098: ("Clean Water Cave", "2F"),
    0x09C: ("Forest of Despair", "Keep 2F"),
    0x09E: ("Forest of Despair", "Keep 2F Trap Room"),
    0x09F: ("Forest of Despair", "Keep 1F Trap Room"),
    0x0A0: ("Forest of Despair", "Keep 1F"),
    0x0A9: ("Ring Cave", "3F"),
    0x0AD: ("Stone Robot", "Heart"),
    0x0AE: ("Stone Robot", "Stairs"),
    0x0B5: ("Agua", "1F"),
    0x0B6: ("Agua", "2F"),
    0x0B7: ("Agua", "3F"),
    0x0B8: ("Agua", "4F"),
    0x0BD: ("Dark Dragon Ship", "Hold"),
    0x0BE: ("Dark Dragon Ship", "Upper Hold"),
    0x0C0: ("Romero", "Graveyard"),
    0x0C1: ("Cave of Light and Dark", "Entrance"),
    0x0C2: ("Cave of Light and Dark", ""),
    0x0C5: ("Krypt", "2F"),
    0x0C6: ("Krypt", "3F"),
    0x0C7: ("Krypt", "4F"),
    0x0C8: ("Krypt", "5F"),
    0x0CE: ("Nabal Castle", "1F"),
    0x0CF: ("Nabal Castle", "2F"),
    0x0D0: ("Dark Dragon Fortress", "2F"),
    0x0D2: ("Dark Dragon Fortress", "1F"),
    0x0D5: ("Nabal Castle", "Grounds"),
    0x0D8: ("Dark Keep", "1F"),
    0x0DB: ("Dark Keep", "4F"),
    0x0DC: ("Dark Keep", "5F"),
    0x0DD: ("Dark Keep", "6F"),
    0x0DF: ("Dark Keep", "8F"),
    0x0E0: ("Wisdon", "Underground 1F"),
    0x0E1: ("Wisdon", "Underground 3F"),
    0x0E2: ("Wisdon", "Underground 2F"),
    0x0E4: ("Undersea Volcano", "1F"),
    0x0E5: ("Undersea Volcano", "2F"),
    0x0E6: ("Undersea Volcano", "3F"),
    0x0E7: ("Undersea Volcano", "4F"),
    0x0EE: ("Mogu's Dream", "Poison Valley"),
    0x0F1: ("Bleak", "House 2F"),
    0x0F3: ("Bleak", "House 2F"),
    0x0F4: ("Bleak", "Dancer's House"),
    0x0F6: ("Bleak", "Chief's House 2F"),
    0x0FE: ("Carmen", ""),
    0x100: ("Cort's Lab", ""),
    0x105: ("Tock", "1F"),
    0x106: ("Tock", "2F"),
    0x107: ("Tock", "3F"),
    0x108: ("Tock", "4F"),
    0x109: ("Auria", "Vault"),
    0x10B: ("Auria", "Lighthouse 2F"),
    0x10D: ("Dragon Temple", "First Trial"),
    0x10E: ("Dragon Temple", "Second Trial"),
    0x10F: ("Dragon Temple", "Rudra's Trial"),
    0x116: ("Mote's Dream", "Tower 3F"),
    0x117: ("Mote's Dream", "Tower 2F"),
    0x121: ("Auria", "Prison"),
    0x122: ("Auria", "House 1F"),
    0x123: ("Auria", "House 2F"),
    0x124: ("Auria", "House 1F"),
    0x125: ("Auria", "House 2F"),
    0x126: ("Auria", "Trap House 1F"),
    0x127: ("Auria", "Trap House 2F"),
    0x128: ("Auria", "Logger's House 1F"),
    0x129: ("Auria", "Logger's House 2F"),
    0x12B: ("Auria", "Ross's House 2F"),
    0x133: ("Arad", "Chief's House"),
    0x13B: ("Gust", "Maestro's House"),
    0x13F: ("Spring", "House"),
    0x143: ("Gust", "Inn"),
    0x14C: ("Gant", "Ox's House"),
    0x14D: ("Gant", "House"),
    0x14F: ("Gant", "Chief's House 2F"),
    0x154: ("Prima", "Guild House 1F"),
    0x155: ("Prima", "Guild House 2F"),
    0x15D: ("Prima", "Inn 2F"),
    0x170: ("Carmen", "Inn"),
    0x17B: ("Spring", "Inn"),
    0x191: ("Scande", "Dig Site"),
    0x195: ("Zog's Castle", "2F"),
    0x196: ("Zog's Castle", "3F"),
    0x19A: ("Pagoda", "1F"),
    0x19B: ("Pagoda", "3F"),
    0x19F: ("Pagoda", "2F"),
    0x1AB: ("Obelisk", "2F"),
    0x1B1: ("Obelisk", "Jade's Throne Room"),
    0x1B4: ("Sealed Cave near Gust", ""),
    0x1B5: ("Tock", "Top"),
    0x1B7: ("Aura Cave", "3F"),
    0x1BC: ("Tunlan Castle", "Deep Basement"),
    0x1BD: ("Weapon Master's Tent", ""),
    0x1BE: ("Drogen", "Chief's House"),
    0x1C5: ("Tunlan Castle", "1F"),
    0x1C9: ("Tunlan Castle", "Side Room"),
    0x1DE: ("Spyre", "2F"),
    0x1E3: ("Scande", "Inn"),
    0x1E5: ("Romero", "Chief's House 1F"),
    0x1EE: ("Sealed Cave near Auria", ""),
    0x1EF: ("Sealed Cave near Carmen", ""),
}
FISH_NAMES = {0x07: "Spring - Pond Fishing Spot", 0x08: "World Map - Master Rod Fishing Spot",
              0x09: "World Map - North Fishing Spot", 0x0B: "World Map - South Fishing Spot"}

# Locations that may become unreachable: the areas that close for good (Nanai falls, the Stone Robot and the Dark Dragon
# ship leave, the dreams end, Tuntar, the Pagoda, Scande sinks, the Obelisk before the drop to the Goddess), plus places
# not proven to stay open (Karma Tower's chests, the Scande dig site, Zog's castle). A missable location never holds a
# progression item, Breath of Fire's own key items included. Camlon castle was proven to stay open (2026-12-20).
MISSABLE = frozenset(
    [f"C{n}" for n in (120, 121, 122, 123, 153, 154, 155, 244, 245, 252, 253, 393,             # Nanai
                       212, 213, 214, 218, 219,                                                 # Stone Robot
                       336, 337, 338, 339, 452,                                                 # Dark Dragon ship
                       56, 57, 58, 59, 403, 404, 405, 406, 407,                                 # Mote's dream
                       380, 381, 382,                                                           # Mogu's dream
                       409, 410, 411, 445, 446, 447,                                            # Pagoda
                       359, 376, 436, 437, 438, 439, 432, 433, 434, 435,                        # Scande, Zog's castle
                       424, 425, 426, 427, 428, 429, 430, 431,                                  # Scande dig site
                       412,                                                                     # Obelisk
                       385, 394,                                                                # Tuntar (closes)
                       144, 145, 146, 147, 148, 149, 150, 152, 156, 157, 158)]                  # Karma Tower
    + ["H21", "H22"])


def _codes(*parts) -> list[str]:
    out: list[str] = []
    for p in parts:
        out += [f"C{n}" for n in range(p[0], p[1] + 1)] if isinstance(p, tuple) else [p]
    return out


# The region of the world's logic each location stands in (bof/__init__.py connects them in story order). A location
# goes to the story point from which it can always be reached (never earlier), so the logic never expects a place
# before the game opens it.
REGIONS: dict[str, list[str]] = {
    "Camlon": _codes("C256", "C384", (20, 25), (32, 35), (464, 467)),
    "Nanai": _codes((120, 123), (153, 155), "C244", "C245", "C252", "C253", "C393"),
    "Winlan": _codes((112, 117), "C451", (64, 70), "C71", "C272", "C448", "C450", (40, 47), (144, 150), "C152",
                     (156, 158)),
    "Tantar": _codes("C416", "C417", "C385", "C394", "C440", "C441", "C449", "C456", "C457"),
    "Forest of Despair": _codes((72, 76), (176, 181), (240, 243), (248, 251)),
    "Romero": _codes("C9", (186, 189), (208, 211), (136, 140)),
    "Agua": _codes((192, 194), (199, 206), "H8"),
    "Stone Robot": _codes((212, 214), "C218", "C219"),
    "Tantar Basement": _codes("C488", "C489"),
    "Ring Cave": _codes("C184", "C264", "C265", (266, 270)),
    "Auria": _codes("C48", "C80", (88, 91), (96, 98), (280, 283), (377, 379), "C418", "C419", "H7", "H23", "C313",
                    "C314", "C284", "C285", "C288", "C289", "C296", "H6"),
    "Arad": _codes("C473"),
    "Krypt": _codes((320, 326), (328, 330), (232, 236)),
    "Karn": _codes((104, 111), "C185", "H19", "H20", "C312", "C286", "C287", (290, 292), (298, 301)),
    "Auria Vault": _codes((304, 311), "C273"),
    "Dark Dragon Ship": _codes((336, 339), "C452"),
    "Gant": _codes("C453", "C454", "C458", "H18"),
    "Ox": _codes((195, 198), "C224", "C225", (346, 351), "C220", "C221"),
    "Nabal": _codes("H14", "H15", "H17", "C340", "C341", "H0"),
    "Wisdon": _codes((352, 356), (360, 367)),
    "Undersea Volcano": _codes("C344", "C345", (368, 372), "C481", "C482"),
    "Gust": _codes("C99", (387, 389), "H1"),
    "Tunlan": _codes((168, 172), "C174", "C216", "C217", "H9"),
    "Mogu's Dream": _codes((380, 382)),
    "Mogu": _codes("C408", "C444", "H5", "H4"),
    "Spyre": _codes("C357", "C358", (82, 86), "H12", "H13"),
    "Mote's Dream": _codes((56, 59), (403, 407)),
    "Spring Pond": ["F7"],
    "Carmen": _codes("C92", "C392", "C19", (395, 398), (400, 402), "C442", "C443", "C160", "H11"),
    "Great Bird": _codes((424, 431), (16, 18), "H16", "F8", "F9", "F11", "C49", "C50", "H2"),
    "Scande": _codes("C359", "C376", (432, 439)),
    "Pagoda": _codes((409, 411), (445, 447)),
    "Obelisk": _codes("C412", "H21", "H22"),
}
REGION_OF: dict[str, str] = {code: region for region, codes in REGIONS.items() for code in codes}

CONTAINER = {0: "Chest", 7: "Drawer"}   # 1-6: trapped chest

# Full English names of the items that can be in the pool (the game shows them shortened to eight letters).
ITEM_NAMES: dict[int, str] = {
    0x0100: "70 Gold", 0x0101: "150 Gold", 0x0102: "300 Gold", 0x0103: "650 Gold", 0x0104: "Empty Gold Bag",
    0x0105: "1200 Gold", 0x0106: "2000 Gold", 0x0107: "3000 Gold",
    0x0108: "Herb", 0x0109: "Cure", 0x010A: "Antidote", 0x010B: "Acorn", 0x010C: "M.Drop", 0x010D: "T.Drop",
    0x010E: "Charm", 0x010F: "Life2", 0x0110: "Marble 1", 0x0111: "Marble 2", 0x0112: "Marble 3", 0x0118: "Shell",
    0x0119: "Apple", 0x011A: "Protein A", 0x011D: "Life", 0x0120: "Bolt Stone", 0x0121: "Fire Stone",
    0x0122: "Cold Stone", 0x0123: "Smoke", 0x0124: "Dark Kiss", 0x0125: "Cure2", 0x0126: "Protein B",
    0x0127: "Sash", 0x0128: "Wisdom Potion", 0x0129: "Strength Potion", 0x012A: "Hourglass", 0x0131: "Clog",
    0x0132: "Agility Potion", 0x0133: "Luck Potion", 0x0134: "Vitality Potion", 0x0173: "Melon",
    # key items (progression; only with key_items shuffled)
    0x013B: "Tablet", 0x013C: "Ring", 0x0153: "Rod 5", 0x0154: "Iron Ore", 0x0155: "Ring Cave Key", 0x0157: "Statue",
    0x015B: "Sphere", 0x015F: "Fife", 0x0160: "Pass", 0x016E: "Bolster", 0x016F: "Maestro",
    0x1105: "Dragon Sword", 0x218A: "Dragon Helmet", 0x218B: "Dragon Armor",
    # weapons
    0x1101: "Bronze Sword", 0x1104: "Long Sword", 0x1108: "Emperor Sword", 0x1109: "Broken Sword",
    0x110E: "Mystic Sword", 0x1116: "Flame Rapier", 0x1121: "Giant Hammer", 0x1122: "Flame Hammer",
    0x1124: "Rage Hammer", 0x1127: "Star Hammer", 0x112B: "Evil Cane", 0x112D: "Icy Cane", 0x1134: "Old Spear",
    0x1136: "Trident", 0x113F: "Mystic Claw", 0x1142: "Dagger", 0x1143: "Dart", 0x1145: "Power Dart",
    0x1146: "Flame Dart", 0x114A: "Icy Dart", 0x1151: "Steel Bow", 0x1153: "Sharp Bow", 0x1155: "Jade Bow",
    0x115B: "Hero Bow", 0x115E: "Rang", 0x115F: "Tri-Rang",
    # armour
    0x2101: "Suede Cape", 0x2108: "Arm Pad", 0x2109: "Wolf Skin", 0x210E: "Flame Armor", 0x210F: "Prison Cloth",
    0x2111: "Icy Armor", 0x2115: "Thief Cloth", 0x2117: "Suede Gown", 0x2119: "Chain Mail", 0x211D: "Life Armor",
    0x211E: "Power Armor", 0x2125: "World Armor", 0x2129: "Earth Robe", 0x212B: "Agile Armor",
    0x212D: "Hunter Cloth", 0x212E: "Clear Cloth", 0x2131: "Gauntlet", 0x2132: "Suede Shield",
    0x2133: "Guard Shield", 0x2134: "Bracelet", 0x2135: "Iron Shield", 0x2137: "Metal Shield", 0x213E: "Wrist",
    0x2140: "Pro Shield", 0x2141: "Love Bracelet", 0x2142: "Wind Bracelet", 0x2143: "Ruby Bracelet",
    0x2145: "Dark Bracelet", 0x2148: "Glove", 0x214A: "Trap Guard", 0x214B: "Light Shield", 0x214C: "Magic Ring",
    0x214D: "Bandage", 0x214F: "Silver Bracelet", 0x2154: "Dragon Shield", 0x2156: "Flame Shield",
    0x2158: "Suede Hat", 0x2159: "Visor", 0x215A: "Hair Band", 0x215D: "Gold Tiara", 0x215E: "Echo Helmet",
    0x2162: "Stone Helmet", 0x2164: "Face Mask", 0x2165: "Agile Helmet", 0x2166: "Nice Hat", 0x2167: "Mystic Staff",
    0x216A: "Head Gear", 0x216B: "Cursed Helmet", 0x216C: "Shell Helmet", 0x2170: "Tide Helmet",
    0x2171: "Skull Helmet", 0x2172: "Power Helmet", 0x2173: "Domino", 0x2174: "Horn Helmet", 0x2176: "Turban",
    0x2178: "Love Hat", 0x217C: "Bronze Helmet", 0x217E: "Sun Helmet", 0x217F: "Wolf Helmet", 0x2180: "Icy Helmet",
    0x2184: "Star Shield", 0x2186: "Skull Ring", 0x2187: "Sky Shield", 0x218C: "Smart Ring", 0x218D: "Dream Ring",
}

# ---------------------------------------------------------------------------------------------------------------


def lorom(bank: int, addr: int) -> int:
    return (bank & 0x7F) * 0x8000 + (addr - 0x8000)


class Rom:
    def __init__(self, data: bytes) -> None:
        if len(data) % 0x8000 == 512:
            data = data[512:]
        if len(data) < 0x100000:
            raise SystemExit("too small for Breath of Fire (USA)")
        self.b = data

    def r8(self, a24: int) -> int:
        return self.b[lorom(a24 >> 16, a24 & 0xFFFF)]

    def r16(self, a24: int) -> int:
        return self.r8(a24) | self.r8(a24 + 1) << 8


def is_key(word: int) -> bool:
    return (word >> 12) & 3 == 0 and word & 0xFF in KEY_IDS


def is_gold(word: int) -> bool:
    return (word >> 12) & 3 == 0 and word & 0xFF < 8


def door_points(rom: Rom) -> dict[int, list[tuple[int, int]]]:
    """Per map, the sheet positions of its door records' sources and of every door leading into it ($87:ABE2)."""
    pts: dict[int, list[tuple[int, int]]] = {}
    for m in range(0x200):
        x = rom.r16(0xA7AA00 + m * 2)
        if not x:
            continue
        x = (x + rom.r8(0xA70000 | x) + 1) & 0xFFFF
        n = rom.r8(0xA70000 | x)
        x += 1
        for _ in range(n):
            f = [rom.r16(0xA70000 | ((x + k) & 0xFFFF)) for k in (0, 2, 4, 6, 8)]
            pts.setdefault(m, []).append((f[0], f[1]))
            pts.setdefault(f[4] & 0x7FFF, []).append((f[2], f[3]))
            x = (x + 11) & 0xFFFF
    return pts


def locate(rom: Rom) -> list[dict]:
    out: list[dict] = []
    for base, kind in ((0x8AA000, KIND_CHEST), (0x8CD800, KIND_HIDDEN)):
        maps_of: dict[int, list[int]] = {}
        for m in range(0x1F0):
            p = rom.r16(base + m * 2)
            if p:
                maps_of.setdefault(p, []).append(m)
        for p, maps in maps_of.items():   # dicts keep insertion order: by first map, as the game's locator walks
            if kind == KIND_CHEST:
                fb = rom.r8(base + p)
                q = base + p + 1
                for e in range(8):
                    x, y, w = rom.r16(q), rom.r16(q + 2), rom.r16(q + 4)
                    out.append(dict(kind=kind, flag=fb * 8 + e, maps=maps, x=x & 0xFFF0, y=y & 0xFFF0,
                                    container=y & 0xF, vanilla=w))
                    q += 6
                    if x & 1:
                        break
            else:
                q = base + p
                for _ in range(64):
                    w0, w1, w2 = rom.r16(q), rom.r16(q + 2), rom.r16(q + 4)
                    out.append(dict(kind=kind, flag=w2 >> 8, maps=maps, x=w0 & 0x7FF0, y=w1 & 0xFFF0, container=0,
                                    vanilla=((w0 & 3) << 12) | 0x0100 | (w2 & 0xFF)))
                    q += 6
                    if w0 & 0x8000:
                        break
    for pc, flag in FISH:
        if rom.r8(pc) != 0xA2:
            raise SystemExit("the fishing code is not where the USA ROM has it")
        out.append(dict(kind=KIND_FISH, flag=flag, maps=[0], x=0, y=0, container=0, vanilla=rom.r16(pc + 1)))
    return out


def code_of(loc: dict) -> str:
    return "CHF"[loc["kind"]] + str(loc["flag"])


def is_key_location(loc: dict) -> bool:
    return code_of(loc) in KEY_LOCATIONS


def eligible(loc: dict) -> bool:
    w = loc["vanilla"]
    if is_key_location(loc):
        return True
    if is_key(w) or (w >> 8) & 0xF != 1:
        return False
    if loc["kind"] == KIND_FISH:
        return not is_gold(w)
    return True


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--rom", required=True)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "bof", "data.py"))
    args = ap.parse_args()
    rom = Rom(open(args.rom, "rb").read())
    pts = door_points(rom)
    locs = [l for l in locate(rom) if eligible(l)]
    for l in locs:
        if l["kind"] == KIND_FISH:
            l["map"] = 0
            continue
        best = None
        for m in l["maps"]:
            for px, py in pts.get(m, []):
                d = abs(px - l["x"]) + abs(py - l["y"])
                if best is None or d < best[0]:
                    best = (d, m)
        l["map"] = best[1] if best else l["maps"][0]
    # names
    rows = []
    groups: dict[str, list[dict]] = {}
    for l in locs:
        code = code_of(l)
        if code not in REGION_OF:
            raise SystemExit(f"no region for {code}")
        if l["kind"] == KIND_FISH:
            name = FISH_NAMES[l["flag"]]
        else:
            if l["map"] not in ROOMS:
                raise SystemExit(f"no name for map {l['map']:03X} ({code})")
            area, room = ROOMS[l["map"]]
            what = "Hidden Item" if l["kind"] == KIND_HIDDEN else CONTAINER.get(l["container"], "Trapped Chest")
            name = f"{area} - {room + ' ' if room else ''}{what}"
        l["code"] = code
        groups.setdefault(name, []).append(l)
    for name, ls in groups.items():
        # the key-item spots are numbered after the others, so the names world 0.2.0 gave stay the same
        plain = sorted((l for l in ls if not is_key_location(l)), key=lambda l: (l["map"], l["y"], l["x"], l["flag"]))
        keys = sorted((l for l in ls if is_key_location(l)), key=lambda l: (l["map"], l["y"], l["x"], l["flag"]))
        for i, l in enumerate(plain + keys):
            l["name"] = name if len(ls) == 1 else f"{name} {i + 1}"
    for l in locs:
        word = (l["vanilla"] & 0x30FF) | 0x0100
        if word not in ITEM_NAMES:
            raise SystemExit(f"no item name for {word:04X} ({l['code']})")
        rows.append((BASE + (l["kind"] << 12) + l["flag"], l["name"], l["kind"], l["flag"], l["map"], l["container"],
                     word, l["code"] in MISSABLE, is_key_location(l), REGION_OF[l["code"]]))
    rows.sort()
    names = [r[1] for r in rows]
    assert len(set(names)) == len(names), "location names must be unique"
    used = sorted({r[6] for r in rows})
    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        f.write('"""Generated by tools/apworld/gen_data.py from the player\'s ROM: derived numbers and our own names only.\n'
                'Do not edit by hand; change the generator and run it again."""\n\n')
        f.write("# (location id, name, kind 0 chest / 1 hidden / 2 fishing, flag, map, container, original item word, "
                "missable, key-item spot, region)\n")
        f.write("LOCATIONS = [\n")
        for r in rows:
            f.write(f"    (0x{r[0]:07X}, {r[1]!r}, {r[2]}, {r[3]}, 0x{r[4]:03X}, {r[5]}, 0x{r[6]:04X}, {r[7]}, {r[8]}, "
                    f"{r[9]!r}),\n")
        f.write("]\n\n# item word -> name (every item the pool can hold)\nITEM_NAMES = {\n")
        for w in used:
            f.write(f"    0x{w:04X}: {ITEM_NAMES[w]!r},\n")
        f.write("}\n")
    print(f"{len(rows)} locations, {len(used)} items -> {args.out}")


if __name__ == "__main__":
    main()
