"""Names and ids. Ids are stable forever: locations 0xB0F0000 + kind << 12 + flag, items 0xB0F0000 + the game's
item word (bits 0-7 id, 8-11 quantity = 1, 12-13 category: 0 item, 1 weapon, 2 armour). Names are made from the
numbers, not the ROM's text; the game shows its own item names."""
from __future__ import annotations

from .rom import KIND_CHEST, KIND_FISH, KIND_HIDDEN, FISH, is_gold, is_key

BASE = 0xB0F0000


def location_id(kind: int, flag: int) -> int:
    return BASE + (kind << 12) + flag


def location_name(kind: int, flag: int) -> str:
    if kind == KIND_CHEST:
        return f"Chest {flag}"
    if kind == KIND_HIDDEN:
        return f"Hidden spot {flag}"
    return f"Fishing spot {flag}"


def item_name(word: int) -> str:
    cat, i = (word >> 12) & 3, word & 0xFF
    if cat == 0:
        return f"Gold bag {i}" if i < 8 else f"Item {i:02X}"
    return f"Weapon {i:02X}" if cat == 1 else f"Armour {i:02X}"


LOCATION_NAME_TO_ID: dict[str, int] = {}
for _f in range(62 * 8):
    LOCATION_NAME_TO_ID[location_name(KIND_CHEST, _f)] = location_id(KIND_CHEST, _f)
for _f in range(256):
    LOCATION_NAME_TO_ID[location_name(KIND_HIDDEN, _f)] = location_id(KIND_HIDDEN, _f)
for _pc, _f in FISH:
    LOCATION_NAME_TO_ID[location_name(KIND_FISH, _f)] = location_id(KIND_FISH, _f)

ITEM_WORDS = [0x0100 | i for i in range(0x80) if not is_key(0x0100 | i)] \
    + [0x1100 | i for i in range(0x60)] + [0x2100 | i for i in range(0xA0)]
ITEM_NAME_TO_ID: dict[str, int] = {item_name(w): BASE + w for w in ITEM_WORDS}
WORD_OF: dict[str, int] = {item_name(w): w for w in ITEM_WORDS}


def is_filler_word(word: int) -> bool:
    return (word >> 12) & 3 == 0 or is_gold(word)
