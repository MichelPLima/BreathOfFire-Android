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

/* Fill out_words[i] with the item word for locs[i] (the vanilla word for a location that does not take part).
 * Returns the number of locations that take part. */
int BofRandoGenerate(const BofRandoLoc *locs, int n, const BofRandoOptions *opt, uint64_t key,
                     uint16_t *out_words);

/* The item's name from its record in the image (8 bytes, the game's letter codes), for the spoiler log. */
void BofRandoItemName(const uint8_t *rom, size_t size, uint16_t word, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
