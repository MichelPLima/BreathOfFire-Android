/* Breath of Fire randomizer v1, "safe shuffle": the generator. See bof_rando_gen.h and docs/RANDOMIZER.md.
 *
 * Locations, all read from the player's ROM (LoROM offsets, verified against the game's own code):
 *   Chests      $8A:A000 + map*2 holds an offset p (0 = none); several maps share one list. Byte $8A:A000+p is
 *               the flag byte (bit n of $7E:5400+byte for entry n); 6-byte entries follow: x, y, item word. An x
 *               with bit 0 set is the last entry; y's low nibble is the container (0 chest, 1-6 trapped, 7 drawer
 *               or pot). Every container gives its item through the same read, LDA $8A:A004,X at $87:9401: a
 *               trap ($87:947B) and a drawer ($87:94FE) re-find the record and jump to $87:93FD after their own
 *               effect or message, so the item word can be swapped regardless of container.
 *   Hidden      $8C:D800 + map*2 holds an offset from $D800; 6-byte records: w0 = x | category (low nibble),
 *               bit 15 = last; w1 = y; w2 = item id (low byte) | flag (high byte). $80:D2FA builds the item word
 *               as (category << 12) | $0100 | id and $87:A2E9 gives it the same way a chest does (gold too).
 *   Fishing     $87:A4C2 returns X = item word from `LDX #word` immediates; four of them are declared
 *               mod_operand (recomp/bank07.cfg). The fishing give ($94:EA6C) has no gold path, so a fishing spot
 *               never receives a gold bag.
 *
 * RNG and fill (the same on every machine for the same seed text and options):
 *   key   = FNV-1a 64 of "BOFRANDO/1|seed=<text>|hidden=h|fishing=f|traps=t"
 *   SplitMix64 from key gives a, b, c: hash8 = hex of (a >> 32); PCG32 (XSH RR, O'Neill's reference seeding)
 *   with initstate = b, initseq = c.
 *   bounded(n) = PCG32 output by rejection: draw r until r >= (2^32 - n) % n, return r % n.
 *   The eligible locations, in Locate order, give the pool of their vanilla words; Fisher-Yates from the top
 *   (i = n-1 .. 1, j = bounded(i+1)); then every eligible fishing spot that got a gold bag swaps with
 *   candidate[bounded(count)] of the eligible non-fishing locations holding a non-gold word, in order. */
#include "bof_rando_gen.h"

#include <stdio.h>
#include <string.h>

static uint32_t lorom(uint32_t bank, uint32_t addr) { return (bank & 0x7F) * 0x8000u + (addr - 0x8000u); }
static uint16_t rd16(const uint8_t *rom, uint32_t off) { return (uint16_t)(rom[off] | rom[off + 1] << 8); }

/* Category-0 item ids that never move: every key, story and quest item, the trade-chain goods, the rods, the bait
 * and the Tonic ingredients. Ours, by id; the shuffle itself reads every item from the player's ROM. */
static const uint8_t kKeyIds[] = {
    0x13, 0x14, 0x15, 0x16, 0x17,              /* Whskrs and the bait */
    0x1E,                                      /* Nails */
    0x2C, 0x2E, 0x2F,                          /* Slab, E.Key, ClnWtr */
    0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,  /* WtrJr, Saw, Tablet, Ring, full WtrJr, KngKey, Paper */
    0x40, 0x42, 0x43, 0x44, 0x45, 0x46,        /* Oath, GnPwdr, LtKey, DkKey, Mirror, Book */
    0x4F, 0x50, 0x51, 0x52, 0x53,              /* Rod1-Rod5 */
    0x54, 0x55, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F,
    0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F,
    0x70, 0x71, 0x72, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79,
};

int BofRandoIsGold(uint16_t word) { return ((word >> 12) & 3) == 0 && (word & 0xFF) < 8; }

int BofRandoIsKey(uint16_t word)
{
    if (((word >> 12) & 3) != 0) return 0;      /* weapons and armour are never progression */
    const uint8_t id = (uint8_t)(word & 0xFF);
    for (size_t i = 0; i < sizeof kKeyIds; i++)
        if (kKeyIds[i] == id) return 1;
    return 0;
}

/* The fishing spots that hold equipment: LDX #word instruction, event flag. Slab ($87:A528, a key item) and the
 * repeatable P.Fish ($87:A54C) stay as they are. */
static const struct { uint32_t pc24; uint16_t flag; } kFish[] = {
    { 0x87A4EDu, 0x07 }, { 0x87A4FFu, 0x08 }, { 0x87A516u, 0x09 }, { 0x87A53Au, 0x0B },
};

int BofRandoLocate(const uint8_t *rom, size_t size, BofRandoLoc *out, int cap)
{
    if (!rom || size < 0x100000) return -1;
    int n = 0;
    /* Chests */
    uint16_t seen[0x200];
    int seen_n = 0;
    for (uint32_t m = 0; m < 0x1F0; m++) {
        const uint16_t p = rd16(rom, lorom(0x8A, 0xA000 + m * 2));
        if (!p) continue;
        int dup = 0;
        for (int i = 0; i < seen_n; i++) dup |= seen[i] == p;
        if (dup) continue;
        seen[seen_n++] = p;
        const uint8_t fb = rom[lorom(0x8A, 0xA000u + p)];
        uint32_t q = 0xA000u + p + 1;
        for (int e = 0; e < 8; e++, q += 6) {
            if (q + 6 > 0x10000) return -1;
            const uint32_t off = lorom(0x8A, q);
            const uint16_t x = rd16(rom, off), y = rd16(rom, off + 2);
            if (n >= cap) return -1;
            BofRandoLoc *l = &out[n++];
            memset(l, 0, sizeof *l);
            l->kind = kBofLocChest;
            l->container = (uint8_t)(y & 0xF);
            l->flag = (uint16_t)(fb * 8 + e);
            l->map = (uint16_t)m;
            l->x = (uint16_t)(x & 0xFFF0);
            l->y = (uint16_t)(y & 0xFFF0);
            l->off = off + 4;
            l->vanilla = rd16(rom, l->off);
            if (x & 1) break;
        }
    }
    /* Hidden search spots */
    seen_n = 0;
    for (uint32_t m = 0; m < 0x1F0; m++) {
        const uint16_t p = rd16(rom, lorom(0x8C, 0xD800 + m * 2));
        if (!p) continue;
        int dup = 0;
        for (int i = 0; i < seen_n; i++) dup |= seen[i] == p;
        if (dup) continue;
        seen[seen_n++] = p;
        uint32_t q = 0xD800u + p;
        for (int k = 0; k < 64; k++, q += 6) {
            if (q + 6 > 0x10000) return -1;
            const uint32_t off = lorom(0x8C, q);
            const uint16_t w0 = rd16(rom, off), w1 = rd16(rom, off + 2), w2 = rd16(rom, off + 4);
            if (n >= cap) return -1;
            BofRandoLoc *l = &out[n++];
            memset(l, 0, sizeof *l);
            l->kind = kBofLocHidden;
            l->flag = (uint16_t)(w2 >> 8);
            l->map = (uint16_t)m;
            l->x = (uint16_t)(w0 & 0x7FF0);
            l->y = (uint16_t)(w1 & 0xFFF0);
            l->off = off;
            l->vanilla = (uint16_t)(((w0 & 3) << 12) | 0x0100 | (w2 & 0xFF));
            if (w0 & 0x8000) break;
        }
    }
    /* Fishing */
    for (size_t i = 0; i < sizeof kFish / sizeof kFish[0]; i++) {
        const uint32_t off = lorom(kFish[i].pc24 >> 16, kFish[i].pc24 & 0xFFFF);
        if (rom[off] != 0xA2) return -1;          /* LDX #imm16 */
        if (n >= cap) return -1;
        BofRandoLoc *l = &out[n++];
        memset(l, 0, sizeof *l);
        l->kind = kBofLocFish;
        l->flag = kFish[i].flag;
        l->off = off;
        l->pc24 = kFish[i].pc24;
        l->vanilla = rd16(rom, off + 1);
    }
    return n;
}

int BofRandoIsApKeyLocation(const BofRandoLoc *l)
{
    static const struct { uint8_t kind; uint16_t flag; } kKeyLocs[] = {
        { kBofLocChest, 71 }, { kBofLocChest, 136 }, { kBofLocChest, 172 }, { kBofLocChest, 265 },
        { kBofLocChest, 473 }, { kBofLocChest, 481 }, { kBofLocChest, 488 },
        { kBofLocHidden, 0 }, { kBofLocHidden, 1 }, { kBofLocHidden, 9 }, { kBofLocHidden, 11 },
        { kBofLocFish, 0x07 }, { kBofLocFish, 0x09 }, { kBofLocFish, 0x0B },
    };
    for (size_t i = 0; i < sizeof kKeyLocs / sizeof kKeyLocs[0]; i++)
        if (kKeyLocs[i].kind == l->kind && kKeyLocs[i].flag == l->flag) return 1;
    return 0;
}

int BofRandoEligible(const BofRandoLoc *l, const BofRandoOptions *opt)
{
    if (BofRandoIsKey(l->vanilla)) return 0;
    if (((l->vanilla >> 8) & 0xF) != 1) return 0;   /* a quantity other than one has no hidden-spot form */
    switch (l->kind) {
    case kBofLocChest:  return l->container == 0 || l->container == 7 || opt->traps;
    case kBofLocHidden: return opt->hidden;
    case kBofLocFish:   return opt->fishing && !BofRandoIsGold(l->vanilla);
    }
    return 0;
}

/* ---- seed and RNG ---------------------------------------------------------------------------------------- */

uint64_t BofRandoSeedKey(const char *seed_text, const BofRandoOptions *opt)
{
    char canon[512];
    snprintf(canon, sizeof canon, "%s|seed=%s|hidden=%d|fishing=%d|traps=%d%s", BOF_RANDO_GENERATOR,
             seed_text ? seed_text : "", opt->hidden ? 1 : 0, opt->fishing ? 1 : 0, opt->traps ? 1 : 0,
             opt->shops ? "|shops=1" : "");
    uint64_t h = 0xCBF29CE484222325ull;
    for (const unsigned char *p = (const unsigned char *)canon; *p; p++) { h ^= *p; h *= 0x100000001B3ull; }
    return h;
}

static uint64_t splitmix64(uint64_t *x)
{
    uint64_t z = (*x += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

void BofRandoHash8(uint64_t key, char out[9])
{
    uint64_t s = key;
    snprintf(out, 9, "%08x", (unsigned)(splitmix64(&s) >> 32));
}

typedef struct Pcg32 { uint64_t state, inc; } Pcg32;

static uint32_t pcg32_next(Pcg32 *r)
{
    const uint64_t old = r->state;
    r->state = old * 6364136223846793005ull + r->inc;
    const uint32_t xs = (uint32_t)(((old >> 18) ^ old) >> 27), rot = (uint32_t)(old >> 59);
    return (xs >> rot) | (xs << ((32 - rot) & 31));
}

static void pcg32_seed(Pcg32 *r, uint64_t initstate, uint64_t initseq)
{
    r->state = 0;
    r->inc = (initseq << 1) | 1u;
    pcg32_next(r);
    r->state += initstate;
    pcg32_next(r);
}

static uint32_t pcg32_bounded(Pcg32 *r, uint32_t n)
{
    const uint32_t threshold = (uint32_t)(0u - n) % n;
    for (;;) {
        const uint32_t v = pcg32_next(r);
        if (v >= threshold) return v % n;
    }
}

int BofRandoGenerate(const BofRandoLoc *locs, int n, const BofRandoOptions *opt, uint64_t key, uint16_t *out_words)
{
    static int idx[kBofRandoMaxLocs], cand[kBofRandoMaxLocs];   /* single-threaded use */
    int m = 0;
    for (int i = 0; i < n; i++) {
        out_words[i] = locs[i].vanilla;
        if (m < kBofRandoMaxLocs && BofRandoEligible(&locs[i], opt)) idx[m++] = i;
    }
    uint64_t s = key;
    splitmix64(&s);                                   /* a: the folder hash */
    const uint64_t b = splitmix64(&s), c = splitmix64(&s);
    Pcg32 rng;
    pcg32_seed(&rng, b, c);
    for (int i = m - 1; i >= 1; i--) {
        const int j = (int)pcg32_bounded(&rng, (uint32_t)(i + 1));
        const uint16_t t = out_words[idx[i]];
        out_words[idx[i]] = out_words[idx[j]];
        out_words[idx[j]] = t;
    }
    for (int k = 0; k < m; k++) {
        const int f = idx[k];
        if (locs[f].kind != kBofLocFish || !BofRandoIsGold(out_words[f])) continue;
        int cn = 0;
        for (int q = 0; q < m; q++)
            if (locs[idx[q]].kind != kBofLocFish && !BofRandoIsGold(out_words[idx[q]])) cand[cn++] = idx[q];
        if (!cn) { out_words[f] = locs[f].vanilla; continue; }   /* cannot happen with the real tables */
        const int g = cand[pcg32_bounded(&rng, (uint32_t)cn)];
        const uint16_t t = out_words[f];
        out_words[f] = out_words[g];
        out_words[g] = t;
    }
    return m;
}

/* ---- shops ---------------------------------------------------------------------------------------------- */

uint16_t BofRandoShopWord(int shop, uint8_t id)
{
    if (shop < kBofShopItemShops) return (uint16_t)(0x0100 | id);
    return id < 0x60 ? (uint16_t)(0x1100 | id) : (uint16_t)(0x2100 | (id - 0x60));
}

/* Shop stock uses its own PCG32 stream (key ^ "SHOP"), so turning shops on never changes the chest placement of
 * the same seed text beyond the key's own change. Per class: Fisher-Yates over the eligible slots in shop order,
 * then any shop that sells one id twice swaps the repeat with a random eligible slot of another shop that takes
 * it without a repeat on either side (up to 64 tries a repeat; a repeat that cannot be fixed is left). */
int BofRandoShops(const uint8_t *rom, size_t size, const BofRandoOptions *opt, uint64_t key, uint8_t *out)
{
    if (!rom || size < lorom(0xA7, 0xFFFF)) return -1;
    for (int b = 0; b < kBofShopBytes; b++) out[b] = rom[lorom(0xA7, kBofShopBase + b)];
    for (int sh = 0; sh < kBofShops; sh++)
        if (rd16(rom, lorom(0xA7, 0xF900 + sh * 2)) != kBofShopBase + sh * 9) return -1;
    if (!opt->shops) return 0;
    uint64_t s = key ^ 0x53484F5053484F50ull;
    const uint64_t b0 = splitmix64(&s), c0 = splitmix64(&s);
    Pcg32 rng;
    pcg32_seed(&rng, b0, c0);
    int total = 0;
    for (int cls = 0; cls < 2; cls++) {
        int slot[kBofShopBytes], m = 0;
        const int first = cls ? kBofShopItemShops : 0, last = cls ? kBofShops : kBofShopItemShops;
        for (int sh = first; sh < last; sh++)
            for (int r = 0; r < 8; r++) {
                const int at = sh * 9 + r;
                if (!out[at]) break;                                     /* list end */
                if (BofRandoIsKey(BofRandoShopWord(sh, out[at]))) continue;
                slot[m++] = at;
            }
        for (int i = m - 1; i >= 1; i--) {
            const int j = (int)pcg32_bounded(&rng, (uint32_t)(i + 1));
            const uint8_t t = out[slot[i]]; out[slot[i]] = out[slot[j]]; out[slot[j]] = t;
        }
        for (int i = 0; i < m; i++) {
            const int sh = slot[i] / 9;
            for (int tries = 0; tries < 64; tries++) {
                int dup = 0;
                for (int r = 0; r < 8; r++) dup |= sh * 9 + r != slot[i] && out[sh * 9 + r] == out[slot[i]];
                if (!dup) break;
                const int k = slot[pcg32_bounded(&rng, (uint32_t)m)], sk = k / 9;
                if (sk == sh) continue;
                int bad = 0;
                for (int r = 0; r < 8; r++) {
                    bad |= out[sk * 9 + r] == out[slot[i]] && sk * 9 + r != k;     /* repeat in the other shop */
                    bad |= out[sh * 9 + r] == out[k] && sh * 9 + r != slot[i];     /* or in this one */
                }
                if (bad) continue;
                const uint8_t t = out[slot[i]]; out[slot[i]] = out[k]; out[k] = t;
            }
        }
        total += m;
    }
    return total;
}

/* ---- names for the spoiler ------------------------------------------------------------------------------- */

void BofRandoItemName(const uint8_t *rom, size_t size, uint16_t word, char *out, size_t cap)
{
    const unsigned cat = (word >> 12) & 3, id = word & 0xFF;
    if (cat == 0 && id < 8) {
        /* gold bag: the amount is the record's word at +9 */
        const uint32_t off = lorom(0xA7, 0xF200 + id * 14);
        if (off + 11 <= size) { snprintf(out, cap, "%uG", (unsigned)rd16(rom, off + 9)); return; }
    }
    uint32_t off;
    switch (cat) {
    case 0: off = lorom(0xA7, 0xF200 + id * 14); break;
    case 1: off = lorom(0xA7, 0xE200 + id * 16); break;
    case 2: off = lorom(0xA7, 0xE800 + id * 16); break;
    default: snprintf(out, cap, "#%04X", word); return;
    }
    size_t n = 0;
    for (int i = 0; i < 8 && off + i < size && n + 1 < cap; i++) {
        const uint8_t c = rom[off + i];
        char ch;
        if (!c) break;
        if (c >= 0xC1 && c <= 0xDA) ch = (char)('A' + c - 0xC1);
        else if (c >= 0x81 && c <= 0x9A) ch = (char)('a' + c - 0x81);
        else if (c >= 0x30 && c <= 0x39) ch = (char)c;
        else if (c == 0x2E || c == 0x28 || c == 0x29 || c == 0x2D) ch = (char)c;
        else if (c == 0x7F) ch = ' ';                         /* the gap in "Herb x9" */
        else ch = '?';
        out[n++] = ch;
    }
    out[n] = 0;
    if (!n) snprintf(out, cap, "#%04X", word);
}
