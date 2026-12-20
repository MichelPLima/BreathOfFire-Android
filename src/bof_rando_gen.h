/* Breath of Fire randomizer v1, "safe shuffle": the generator (src/bof_rando_gen.c).
 *
 * Pure C with no engine dependencies, so the game (src/bof_rando.c) and the self-test (tools/rando/check.c) run
 * the very same code. Every location is read from the player's own ROM image at run time; nothing ROM-derived
 * is kept in the source. */
#ifndef BOF_RANDO_GEN_H
#define BOF_RANDO_GEN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bump when the placement for a given seed and options would change: it is part of the seed hash, so a new
 * generator never reuses an old seed's save folder. */
#define BOF_RANDO_GENERATOR "BOFRANDO/1"

enum { kBofLocChest = 0, kBofLocHidden = 1, kBofLocFish = 2 };
enum { kBofRandoMaxLocs = 512 };

typedef struct BofRandoLoc {
    uint8_t kind;          /* kBofLoc* */
    uint8_t container;     /* chests: the low nibble of the record's y (0 chest, 1-6 trapped, 7 drawer/pot) */
    uint16_t flag;         /* collected flag: chest $7E:5400 bit, hidden $7E:54D0 bit, fishing event flag */
    uint16_t map;          /* the first map that uses the record (spoiler only) */
    uint16_t x, y;         /* map pixels (spoiler only) */
    uint16_t vanilla;      /* the item word the ROM holds there */
    uint32_t off;          /* ROM offset: chest item word, hidden record w0, or the fishing LDX opcode */
    uint32_t pc24;         /* fishing: the LDX #word instruction (a mod_operand site); else 0 */
} BofRandoLoc;

typedef struct BofRandoOptions {
    int hidden;            /* hidden search spots */
    int fishing;           /* the four one-time fishing secret spots that hold equipment */
    int traps;             /* trapped chests (container 1-6) */
    int shops;             /* shop stock (v2): part of the seed key only when on, so v1 seeds keep their hash */
} BofRandoOptions;

/* All candidate locations in the image, in a fixed order (chests by list, hidden spots by list, fishing in code
 * order). Returns the count, or -1 if the image does not look like the USA ROM's layout. */
int BofRandoLocate(const uint8_t *rom, size_t size, BofRandoLoc *out, int cap);

/* Key and progression items (and the Tonic ingredients, rods and quest items) never move. */
int BofRandoIsKey(uint16_t word);
int BofRandoIsGold(uint16_t word);

/* The seed key: 64-bit FNV-1a of the canonical string "BOFRANDO/1|seed=<text>|hidden=h|fishing=f|traps=t"
 * (h, f, t are 0 or 1; the text is used byte for byte, so it must already be trimmed). */
uint64_t BofRandoSeedKey(const char *seed_text, const BofRandoOptions *opt);
/* The seed's folder name: eight lowercase hex digits from the key (see bof_rando_gen.c). */
void BofRandoHash8(uint64_t key, char out[9]);

/* Does this location take part with these options? */
int BofRandoEligible(const BofRandoLoc *loc, const BofRandoOptions *opt);

/* Archipelago only: the spots that hold a key item the APWorld can shuffle (its key_items option): chests 71 (I.Ore),
 * 136 (Tablet), 172 (Bolster), 265 (Ring), 473 (Fife), 481 (Sphere), 488 (Key); hidden spots 0 (Statue), 1 (Maestro),
 * 9 (Rod5), 11 (Pass); fishing spots 7, 9 and 0x0B (DragonAR, DragonSD, DragonHT). tools/apworld/gen_data.py
 * KEY_LOCATIONS has the same list. */
int BofRandoIsApKeyLocation(const BofRandoLoc *loc);

/* Fill out_words[i] with the item word for locs[i] (the vanilla word for a location that does not take part).
 * Returns the number of locations that take part. */
int BofRandoGenerate(const BofRandoLoc *locs, int n, const BofRandoOptions *opt, uint64_t key,
                     uint16_t *out_words);

/* Shops: 36 lists of 8 one-byte ids at the pointers in $A7:F900 (shops 0-17 sell items, 18-35 equipment: id < $60
 * a weapon, else armour id + $60; a zero ends a list early). kBofShopBytes covers every list ($A7:F964-$FA9F,
 * 9 bytes a shop: 8 ids and the shop's own byte). */
enum { kBofShops = 36, kBofShopItemShops = 18, kBofShopBase = 0xF964, kBofShopBytes = 36 * 9 };
/* Fill out[] (indexed by bank-$A7 address - kBofShopBase) with the shop bytes, shuffled when opt->shops: each class's
 * ids among its own shops, key items and list ends left in place, no shop selling one id twice. Returns -1 if the
 * shop table is not laid out as in the USA ROM, else the number of slots that take part. */
int BofRandoShops(const uint8_t *rom, size_t size, const BofRandoOptions *opt, uint64_t key, uint8_t *out);
/* The shop slot's item word (for names and checks). */
uint16_t BofRandoShopWord(int shop, uint8_t id);

/* The item's name from its record in the image (8 bytes, the game's letter codes), for the spoiler log. */
void BofRandoItemName(const uint8_t *rom, size_t size, uint16_t word, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
