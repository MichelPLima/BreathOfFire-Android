"""Reads the locations from the player's Breath of Fire (USA) ROM, exactly as the game's own locator does
(src/bof_rando_gen.c, BofRandoLocate and BofRandoEligible). Nothing from the ROM is stored in this package:
the tables are read when a seed is generated."""
from __future__ import annotations

from dataclasses import dataclass

KIND_CHEST, KIND_HIDDEN, KIND_FISH = 0, 1, 2

# Category-0 item ids that never move: key, story and quest items, trade goods, rods, bait, Tonic ingredients.
KEY_IDS = frozenset([
    0x13, 0x14, 0x15, 0x16, 0x17, 0x1E, 0x2C, 0x2E, 0x2F,
    0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x42, 0x43, 0x44, 0x45, 0x46,
    0x4F, 0x50, 0x51, 0x52, 0x53,
    0x54, 0x55, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F,
    0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F,
    0x70, 0x71, 0x72, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79,
])

# The fishing spots that hold equipment: the LDX #word instruction and its event flag.
FISH = ((0x87A4ED, 0x07), (0x87A4FF, 0x08), (0x87A516, 0x09), (0x87A53A, 0x0B))


@dataclass(frozen=True)
class Loc:
    kind: int
    flag: int
    container: int
    vanilla: int


class RomError(Exception):
    pass


def _lorom(bank: int, addr: int) -> int:
    return (bank & 0x7F) * 0x8000 + (addr - 0x8000)


def _rd16(rom: bytes, off: int) -> int:
    return rom[off] | rom[off + 1] << 8


def is_gold(word: int) -> bool:
    return (word >> 12) & 3 == 0 and word & 0xFF < 8


def is_key(word: int) -> bool:
    return (word >> 12) & 3 == 0 and word & 0xFF in KEY_IDS


def locate(rom: bytes) -> list[Loc]:
    if len(rom) % 0x8000 == 512:
        rom = rom[512:]   # a copier header
    if len(rom) < 0x100000:
        raise RomError("too small for Breath of Fire")
    out: list[Loc] = []
    seen: set[int] = set()
    for m in range(0x1F0):
        p = _rd16(rom, _lorom(0x8A, 0xA000 + m * 2))
        if not p or p in seen:
            continue
        seen.add(p)
        fb = rom[_lorom(0x8A, 0xA000 + p)]
        q = 0xA000 + p + 1
        for e in range(8):
            if q + 6 > 0x10000:
                raise RomError("chest table out of range")
            off = _lorom(0x8A, q)
            x, y = _rd16(rom, off), _rd16(rom, off + 2)
            out.append(Loc(KIND_CHEST, fb * 8 + e, y & 0xF, _rd16(rom, off + 4)))
            q += 6
            if x & 1:
                break
    seen.clear()
    for m in range(0x1F0):
        p = _rd16(rom, _lorom(0x8C, 0xD800 + m * 2))
        if not p or p in seen:
            continue
        seen.add(p)
        q = 0xD800 + p
        for _ in range(64):
            if q + 6 > 0x10000:
                raise RomError("hidden-spot table out of range")
            off = _lorom(0x8C, q)
            w0, w2 = _rd16(rom, off), _rd16(rom, off + 4)
            out.append(Loc(KIND_HIDDEN, w2 >> 8, 0, ((w0 & 3) << 12) | 0x0100 | (w2 & 0xFF)))
            q += 6
            if w0 & 0x8000:
                break
    for pc, flag in FISH:
        off = _lorom(pc >> 16, pc & 0xFFFF)
        if rom[off] != 0xA2:
            raise RomError("the fishing code is not where the USA ROM has it")
        out.append(Loc(KIND_FISH, flag, 0, _rd16(rom, off + 1)))
    return out


def eligible(loc: Loc) -> bool:
    """Every container (traps and drawers too), hidden spot and Dragon-gear fishing spot, like the game's
    Archipelago location set: never a key item, never a quantity other than one, never gold at a fishing spot."""
    if is_key(loc.vanilla) or (loc.vanilla >> 8) & 0xF != 1:
        return False
    if loc.kind == KIND_FISH:
        return not is_gold(loc.vanilla)
    return True
