/* Randomizer generator self-test: bof_rando_check <rom.sfc> [seeds]
 *
 * Reads the player's own ROM (never written) and runs the generator in src/bof_rando_gen.c, the same code the
 * game runs, over N seeds (default 10,000) for each preset's options. Per seed it checks:
 *   - the multiset of item words over all locations is unchanged (no item duplicated or lost);
 *   - every key item, and every location that does not take part, keeps its vanilla word;
 *   - no fishing spot holds a gold bag;
 *   - a second run of the same seed gives the same placement (deterministic).
 * It also checks the location counts (335 chests, 25 hidden spots, 4 fishing spots) and prints a golden
 * placement fingerprint for seed "BOF" so two machines can compare. Exit 0 = pass. */
#include "bof_rando_gen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp16(const void *a, const void *b) { return (int)*(const uint16_t *)a - (int)*(const uint16_t *)b; }

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <rom.sfc> [seeds]\n", argv[0]); return 2; }
    const int seeds = argc > 2 ? atoi(argv[2]) : 10000;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    static uint8_t rom[4 << 20];
    size_t size = fread(rom, 1, sizeof rom, f);
    fclose(f);
    if (size % 0x8000 == 0x200) { memmove(rom, rom + 0x200, size - 0x200); size -= 0x200; }

    static BofRandoLoc locs[kBofRandoMaxLocs];
    const int n = BofRandoLocate(rom, size, locs, kBofRandoMaxLocs);
    int counts[3] = { 0 }, keys = 0;
    for (int i = 0; i < n; i++) { counts[locs[i].kind]++; keys += BofRandoIsKey(locs[i].vanilla); }
    printf("locations: %d (chests %d, hidden %d, fishing %d), key items held: %d\n", n, counts[0], counts[1], counts[2], keys);
    int fail = 0;
    if (n < 0 || counts[0] != 335 || counts[1] != 25 || counts[2] != 4) { printf("FAIL: location counts\n"); fail = 1; }
    /* --ap-locations: the Archipelago location set (every container, hidden and fishing option on, plus the key-item
     * spots, marked "key"), one line each, "kind flag vanilla [key]", for comparing with the APWorld's table
     * (tools/apworld/gen_data.py, tools/apworld/bof/data.py). */
    if (argc > 2 && !strcmp(argv[2], "--ap-locations")) {
        const BofRandoOptions all = { 1, 1, 1, 0 };
        for (int i = 0; i < n; i++) {
            const int key = BofRandoIsApKeyLocation(&locs[i]);
            if (key || BofRandoEligible(&locs[i], &all))
                printf("%d %d %04X%s\n", locs[i].kind, locs[i].flag, locs[i].vanilla, key ? " key" : "");
        }
        return fail;
    }

    static const BofRandoOptions presets[] = { { 1, 0, 1, 0 }, { 0, 0, 1, 0 }, { 1, 1, 1, 0 }, { 0, 1, 0, 0 }, { 1, 0, 0, 0 } };
    static const char *const pname[] = { "standard", "chests", "everything", "fish-only+chests", "no-traps" };
    static uint16_t a[kBofRandoMaxLocs], b[kBofRandoMaxLocs], s1[kBofRandoMaxLocs], s2[kBofRandoMaxLocs];
    for (size_t p = 0; p < sizeof presets / sizeof presets[0] && n > 0; p++) {
        long moved = 0; int eligible = 0, bad = 0;
        for (int s = 0; s < seeds && bad < 5; s++) {
            char text[32];
            snprintf(text, sizeof text, "%d", s);
            const uint64_t key = BofRandoSeedKey(text, &presets[p]);
            eligible = BofRandoGenerate(locs, n, &presets[p], key, a);
            BofRandoGenerate(locs, n, &presets[p], key, b);
            if (memcmp(a, b, n * sizeof a[0])) { printf("FAIL %s seed %s: not deterministic\n", pname[p], text); bad++; }
            for (int i = 0; i < n; i++) {
                s1[i] = locs[i].vanilla; s2[i] = a[i];
                if (a[i] != locs[i].vanilla) moved++;
                if (!BofRandoEligible(&locs[i], &presets[p]) && a[i] != locs[i].vanilla) { printf("FAIL %s seed %s: fixed location %d moved\n", pname[p], text, i); bad++; }
                if (BofRandoIsKey(a[i]) && a[i] != locs[i].vanilla) { printf("FAIL %s seed %s: key item %04X placed at %d\n", pname[p], text, a[i], i); bad++; }
                if (locs[i].kind == kBofLocFish && BofRandoIsGold(a[i])) { printf("FAIL %s seed %s: gold at a fishing spot\n", pname[p], text); bad++; }
            }
            qsort(s1, n, 2, cmp16); qsort(s2, n, 2, cmp16);
            if (memcmp(s1, s2, n * 2)) { printf("FAIL %s seed %s: items duplicated or lost\n", pname[p], text); bad++; }
        }
        printf("%-18s %d seeds, %d locations take part, %.1f moved per seed: %s\n", pname[p], seeds, eligible,
               (double)moved / seeds, bad ? "FAIL" : "ok");
        fail |= bad != 0;
    }
    /* Shops: per class the multiset is kept, key items and list ends stay, no shop sells one id twice (counted). */
    {
        static uint8_t base[kBofShopBytes], a1[kBofShopBytes], a2[kBofShopBytes];
        BofRandoOptions off = { 1, 0, 1, 0 }, on = { 1, 0, 1, 1 };
        int bad = 0, slots = 0;
        long repeats = 0, moved = 0;
        if (BofRandoShops(rom, size, &off, 0, base) != 0) { printf("FAIL: shop table layout\n"); bad++; }
        for (int s = 0; s < seeds && bad < 5; s++) {
            char text[32];
            snprintf(text, sizeof text, "%d", s);
            const uint64_t key = BofRandoSeedKey(text, &on);
            slots = BofRandoShops(rom, size, &on, key, a1);
            BofRandoShops(rom, size, &on, key, a2);
            if (memcmp(a1, a2, sizeof a1)) { printf("FAIL shops seed %s: not deterministic\n", text); bad++; }
            for (int cls = 0; cls < 2; cls++) {
                int h1[256] = { 0 }, h2[256] = { 0 };
                for (int sh = cls ? 18 : 0; sh < (cls ? 36 : 18); sh++)
                    for (int r = 0; r < 9; r++) {
                        const int at = sh * 9 + r;
                        if (r == 8) { if (a1[at] != base[at]) { printf("FAIL shops seed %s: shop byte 8 changed\n", text); bad++; } continue; }
                        h1[base[at]]++; h2[a1[at]]++;
                        moved += a1[at] != base[at];
                        const int keyb = !base[at] || BofRandoIsKey(BofRandoShopWord(sh, base[at]));
                        const int keya = !a1[at] || BofRandoIsKey(BofRandoShopWord(sh, a1[at]));
                        if ((keyb || keya) && a1[at] != base[at]) { printf("FAIL shops seed %s: key item or list end moved\n", text); bad++; }
                        for (int q = 0; q < r; q++) repeats += a1[at] && a1[sh * 9 + q] == a1[at] && base[sh * 9 + q] != base[at];
                    }
                if (memcmp(h1, h2, sizeof h1)) { printf("FAIL shops seed %s: stock duplicated or lost\n", text); bad++; }
            }
        }
        printf("%-18s %d seeds, %d slots take part, %.1f moved per seed, %ld new repeats in a shop: %s\n", "shops", seeds, slots,
               (double)moved / seeds, repeats, bad || repeats ? "FAIL" : "ok");
        fail |= bad != 0 || repeats != 0;
    }
    /* Golden fingerprint: same seed and options must give this on every machine. */
    const BofRandoOptions std = { 1, 0, 1, 0 };
    const uint64_t key = BofRandoSeedKey("BOF", &std);
    char h8[9];
    BofRandoHash8(key, h8);
    BofRandoGenerate(locs, n, &std, key, a);
    uint32_t fp = 2166136261u;
    for (int i = 0; i < n; i++) { fp = (fp ^ (a[i] & 0xFF)) * 16777619u; fp = (fp ^ (a[i] >> 8)) * 16777619u; }
    printf("seed \"BOF\" standard: key %016llx hash %s placement fnv %08x\n", (unsigned long long)key, h8, (unsigned)fp);
    printf("%s\n", fail ? "FAIL" : "PASS");
    return fail;
}
