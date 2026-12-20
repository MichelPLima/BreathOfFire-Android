/*
 * Breath of Fire: seeded randomizer v1, "safe shuffle".
 *
 * Shuffles the non-key items among the chests (gold bags included; drawers and pots too, trapped chests as an
 * option), the hidden search spots and, as an option, the four fishing secret spots that hold equipment. Key and
 * progression items never move, so every seed is beatable by construction. The generator and its exact RNG are
 * in src/bof_rando_gen.c; docs/RANDOMIZER.md is the player's page.
 *
 * Settings come from randomizer.ini in the data folder, written by the Companion launcher (never by hand):
 *   [Randomizer]  Enabled=on|off  Seed=<text>  NewSeed=keep|new
 *                 Preset=standard|chests|everything|custom  Hidden=on|off  Fishing=on|off  Traps=on|off
 * NewSeed=new (or an empty seed) picks a random seed text at start and writes it back with NewSeed=keep.
 * Test overrides, never saved: BOF_RANDO=on|off, BOF_RANDO_SEED, BOF_RANDO_PRESET.
 *
 * Applying: nothing is written into the cartridge image (writing the chest tables in memory sent 533 compiled
 * bodies to the interpreter). Two mod_hooks put the placed word in $00/$01 where the game has just read a chest's
 * or hidden spot's item, and the fishing item words are mod_operand sites. The ROM file is never touched. Each seed keeps its own battery save and save states in saves/rando/<hash8>/ (under the
 * language's folder when a translation is on), beside seed.json (seed, options, the full placement) and
 * spoiler.txt. A seed.json already there is loaded rather than regenerated. Achievements are off for the
 * session: a shuffled game is not the game the achievement set describes.
 */
#include "bof_rando.h"
#include "bof_debalance.h"
#include "bof_rando_gen.h"
#include "bof_ap.h"
#include "bof_lang.h"

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "host_paths.h"
#include "mod_hook.h"
#include "mod_operand.h"
#include "snes_settings_menu.h"
#include "achievements/snes_ra.h"
#include "snes/snes.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

extern void MkDir(const char *path);   /* desktop host */

static const char kIni[] = "randomizer.ini";
static const char *const kPresets[] = { "standard", "chests", "everything", "custom" };

typedef struct Config {
    int enabled, new_seed, preset, shops;
    BofRandoOptions custom;
    char seed[65];
} Config;

static int s_active;
static Config s_cfg;
static BofRandoOptions s_opt;
static uint64_t s_key;
static char s_hash[9];
static char s_root[256];            /* save root, relative to the data folder */
static int s_loaded;                /* placement came from an existing seed.json */
static int s_eligible, s_moved;
static BofRandoLoc s_locs[kBofRandoMaxLocs];
static uint16_t s_words[kBofRandoMaxLocs];
static int s_n;
static uint8_t s_shop[kBofShopBytes];   /* shop bytes as sold this seed */
static int s_shops_on;

/* ---- randomizer.ini --------------------------------------------------------------------------------------- */

static int on_word(const char *v) { return !strcmp(v, "on") || !strcmp(v, "1") || !strcmp(v, "true") || !strcmp(v, "yes"); }

static void clean_seed(const char *in, char *out, size_t cap)
{
    while (*in == ' ' || *in == '\t') in++;
    size_t n = 0;
    for (; *in && n + 1 < cap; in++)
        if ((unsigned char)*in >= 0x20 && (unsigned char)*in < 0x7F) out[n++] = *in;
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}

static void read_config(Config *c)
{
    memset(c, 0, sizeof *c);
    c->custom.hidden = 1; c->custom.traps = 1;
    char path[1024], line[512];
    if (snesrecomp_exe_dir_path(kIni, path, sizeof path)) {
        FILE *f = fopen(path, "rb");
        int in_section = 0;
        while (f && fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] == '[') { in_section = !strncmp(line, "[Randomizer]", 12); continue; }
            char *eq = strchr(line, '=');
            if (!in_section || !eq || line[0] == '#' || line[0] == ';') continue;
            *eq = 0;
            char key[64], val[256];
            clean_seed(line, key, sizeof key);
            clean_seed(eq + 1, val, sizeof val);
            if (!strcmp(key, "Seed")) { clean_seed(eq + 1, c->seed, sizeof c->seed); continue; }
            for (char *p = val; *p; p++) *p = (char)tolower((unsigned char)*p);
            if (!strcmp(key, "Enabled")) c->enabled = on_word(val);
            else if (!strcmp(key, "NewSeed")) c->new_seed = !strcmp(val, "new");
            else if (!strcmp(key, "Preset")) { for (int i = 0; i < 4; i++) if (!strcmp(val, kPresets[i])) c->preset = i; }
            else if (!strcmp(key, "Hidden")) c->custom.hidden = on_word(val);
            else if (!strcmp(key, "Fishing")) c->custom.fishing = on_word(val);
            else if (!strcmp(key, "Traps")) c->custom.traps = on_word(val);
            else if (!strcmp(key, "Shops")) c->shops = on_word(val);
        }
        if (f) fclose(f);
    }
    const char *e;
    if ((e = getenv("BOF_RANDO")) && *e) c->enabled = on_word(e);
    if ((e = getenv("BOF_RANDO_SEED")) && *e) { clean_seed(e, c->seed, sizeof c->seed); c->new_seed = 0; }
    if ((e = getenv("BOF_RANDO_SHOPS")) && *e) c->shops = on_word(e);
    if ((e = getenv("BOF_RANDO_PRESET")) && *e) for (int i = 0; i < 4; i++) if (!strcmp(e, kPresets[i])) c->preset = i;
}

static BofRandoOptions options_of(const Config *c)
{
    BofRandoOptions o;
    switch (c->preset) {
    case 1: o = (BofRandoOptions){ 0, 0, 1, 0 }; break;   /* chests: every chest, drawer and pot, traps included */
    case 2: o = (BofRandoOptions){ 1, 1, 1, 0 }; break;   /* everything */
    case 3: o = c->custom; break;
    default: o = (BofRandoOptions){ 1, 0, 1, 0 }; break;  /* standard: chests and hidden spots */
    }
    o.shops = c->shops;                                    /* its own row, with any preset */
    return o;
}

/* A new seed text: 10 letters and digits (no 0/O/1/I) from the clock and the process. */
static void random_seed(char *out, size_t cap)
{
    static const char kAlpha[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    uint64_t x = (uint64_t)time(NULL) ^ ((uint64_t)clock() << 32) ^ (uint64_t)(uintptr_t)&x;
#ifdef _WIN32
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    x ^= (uint64_t)q.QuadPart * 0x9E3779B97F4A7C15ull;
    x ^= (uint64_t)GetCurrentProcessId() << 17;
#endif
    size_t n = 0;
    for (; n < 10 && n + 1 < cap; n++) {
        x ^= x >> 33; x *= 0xFF51AFD7ED558CCDull; x ^= x >> 33; x *= 0xC4CEB9FE1A85EC53ull; x ^= x >> 33;
        out[n] = kAlpha[x % 32];
    }
    out[n] = 0;
}

/* Rewrite Seed= and NewSeed= in randomizer.ini, keeping every other line as it is. */
static void write_back_seed(const char *seed)
{
    char path[1024];
    if (!snesrecomp_exe_dir_path(kIni, path, sizeof path)) return;
    char *text = NULL;
    size_t len = 0;
    FILE *f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (sz > 0 && sz < (1 << 20) && (text = (char *)malloc((size_t)sz + 1)) != NULL) {
            len = fread(text, 1, (size_t)sz, f);
            text[len] = 0;
        }
        fclose(f);
    }
    FILE *o = fopen(path, "wb");
    if (!o) { free(text); fprintf(stderr, "[rando] cannot write %s\n", path); return; }
    int in_section = 0, has_section = 0, wrote_seed = 0, wrote_new = 0;
    char *p = text;
    while (p && *p) {
        char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        char line[512];
        snprintf(line, sizeof line, "%.*s", (int)(n < 511 ? n : 511), p);
        line[strcspn(line, "\r")] = 0;
        if (line[0] == '[') {
            if (in_section) {   /* leaving our section: add what was missing */
                if (!wrote_seed) fprintf(o, "Seed=%s\n", seed);
                if (!wrote_new) fprintf(o, "NewSeed=keep\n");
                wrote_seed = wrote_new = 1;
            }
            in_section = !strncmp(line, "[Randomizer]", 12);
            has_section |= in_section;
            fprintf(o, "%s\n", line);
        } else {
            char key[64] = "";
            const char *eq = strchr(line, '=');
            if (in_section && eq && eq - line < 63) {
                snprintf(key, sizeof key, "%.*s", (int)(eq - line), line);
                char trimmed[64];
                clean_seed(key, trimmed, sizeof trimmed);
                snprintf(key, sizeof key, "%s", trimmed);
            }
            if (!strcmp(key, "Seed")) { if (!wrote_seed) fprintf(o, "Seed=%s\n", seed); wrote_seed = 1; }
            else if (!strcmp(key, "NewSeed")) { if (!wrote_new) fprintf(o, "NewSeed=keep\n"); wrote_new = 1; }
            else fprintf(o, "%s\n", line);
        }
        p = nl ? nl + 1 : NULL;
    }
    if (!has_section) fprintf(o, "[Randomizer]\n");
    if (!wrote_seed) fprintf(o, "Seed=%s\n", seed);
    if (!wrote_new) fprintf(o, "NewSeed=keep\n");
    fclose(o);
    free(text);
}

/* ---- seed.json -------------------------------------------------------------------------------------------- */

static const char *kind_name(int k) { return k == kBofLocChest ? "chest" : k == kBofLocHidden ? "hidden" : "fish"; }

static int data_path(const char *leaf, char *out, size_t cap)
{
    char rel[400];
    snprintf(rel, sizeof rel, "%s/%s", s_root, leaf);
    return snesrecomp_exe_dir_path(rel, out, cap);
}

/* The placement from an existing seed.json; 0 (and nothing changed) unless every entry matches this ROM. */
static int load_placement(void)
{
    char path[1024], line[256];
    if (!data_path("seed.json", path, sizeof path)) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static uint16_t words[kBofRandoMaxLocs];
    for (int i = 0; i < s_n; i++) words[i] = s_locs[i].vanilla;
    int entries = 0, ok = 1, gen_ok = 0;
    while (fgets(line, sizeof line, f)) {
        if (strstr(line, "\"generator\": \"" BOF_RANDO_GENERATOR "\"")) gen_ok = 1;
        const char *p = strstr(line, "{\"kind\":");
        if (!p) continue;
        char kind[16];
        int flag;
        unsigned van, item;
        if (sscanf(p, "{\"kind\":\"%15[a-z]\",\"flag\":%d,\"vanilla\":\"%x\",\"item\":\"%x\"", kind, &flag, &van, &item) != 4) { ok = 0; break; }
        int found = -1;
        for (int i = 0; i < s_n && found < 0; i++)
            if (!strcmp(kind, kind_name(s_locs[i].kind)) && s_locs[i].flag == flag && s_locs[i].vanilla == van &&
                BofRandoEligible(&s_locs[i], &s_opt)) found = i;
        if (found < 0 || BofRandoIsKey((uint16_t)item) || ((item >> 8) & 0xF) != 1 ||
            (s_locs[found].kind == kBofLocFish && BofRandoIsGold((uint16_t)item))) { ok = 0; break; }
        words[found] = (uint16_t)item;
        entries++;
    }
    fclose(f);
    int eligible = 0;
    for (int i = 0; i < s_n; i++) eligible += BofRandoEligible(&s_locs[i], &s_opt);
    if (!ok || !gen_ok || entries != eligible) {
        fprintf(stderr, "[rando] %s does not match this game; generating the seed again\n", path);
        return 0;
    }
    memcpy(s_words, words, sizeof(uint16_t) * (size_t)s_n);
    return 1;
}

static void write_files(const uint8_t *rom, size_t size)
{
    char path[1024];
    /* make saves/.../rando/<hash> one level at a time */
    char partial[256];
    for (size_t i = 0; s_root[i]; i++)
        if (s_root[i] == '/') {
            snprintf(partial, sizeof partial, "%.*s", (int)i, s_root);
            if (snesrecomp_exe_dir_path(partial, path, sizeof path)) MkDir(path);
        }
    if (snesrecomp_exe_dir_path(s_root, path, sizeof path)) MkDir(path);
    if (s_loaded) return;

    if (data_path("seed.json", path, sizeof path)) {
        FILE *f = fopen(path, "wb");
        if (f) {
            fprintf(f, "{\n  \"generator\": \"%s\",\n  \"seed\": \"", BOF_RANDO_GENERATOR);
            for (const char *p = s_cfg.seed; *p; p++) fprintf(f, (*p == '"' || *p == '\\') ? "\\%c" : "%c", *p);
            fprintf(f, "\",\n  \"hash\": \"%s\",\n  \"options\": {\"preset\": \"%s\", \"hidden\": %s, \"fishing\": %s, \"traps\": %s, \"shops\": %s},\n",
                    s_hash, kPresets[s_cfg.preset], s_opt.hidden ? "true" : "false", s_opt.fishing ? "true" : "false",
                    s_opt.traps ? "true" : "false", s_opt.shops ? "true" : "false");
            fprintf(f, "  \"placement\": [\n");
            int first = 1;
            for (int i = 0; i < s_n; i++) {
                if (!BofRandoEligible(&s_locs[i], &s_opt)) continue;
                fprintf(f, "%s    {\"kind\":\"%s\",\"flag\":%d,\"vanilla\":\"%04X\",\"item\":\"%04X\"}", first ? "" : ",\n",
                        kind_name(s_locs[i].kind), s_locs[i].flag, s_locs[i].vanilla, s_words[i]);
                first = 0;
            }
            fprintf(f, "\n  ]\n}\n");
            fclose(f);
        }
    }
    if (data_path("spoiler.txt", path, sizeof path)) {
        FILE *f = fopen(path, "wb");
        if (!f) return;
        fprintf(f, "Breath of Fire randomizer (%s)\nSeed:    %s\nHash:    %s\nPreset:  %s (hidden spots %s, fishing spots %s, trapped chests %s)\n",
                BOF_RANDO_GENERATOR, s_cfg.seed, s_hash, kPresets[s_cfg.preset], s_opt.hidden ? "on" : "off",
                s_opt.fishing ? "on" : "off", s_opt.traps ? "on" : "off");
        fprintf(f, "Shuffled: %d locations, %d hold a different item. Key items stay where they are.\n\n", s_eligible, s_moved);
        fprintf(f, "Kind    Flag  Map  X     Y      Item       (was)\n");
        for (int i = 0; i < s_n; i++) {
            if (!BofRandoEligible(&s_locs[i], &s_opt)) continue;
            char now[24], was[24];
            BofRandoItemName(rom, size, s_words[i], now, sizeof now);
            BofRandoItemName(rom, size, s_locs[i].vanilla, was, sizeof was);
            const char *kind = s_locs[i].kind == kBofLocChest
                ? (s_locs[i].container == 0 ? "chest" : s_locs[i].container == 7 ? "drawer" : "trap")
                : kind_name(s_locs[i].kind);
            if (s_locs[i].kind == kBofLocFish)
                fprintf(f, "%-7s %4d  ---  ----  -----  %-10s (%s)\n", kind, s_locs[i].flag, now, was);
            else
                fprintf(f, "%-7s %4d  %03X  %4d  %5d  %-10s (%s)\n", kind, s_locs[i].flag, s_locs[i].map,
                        s_locs[i].x / 16, s_locs[i].y / 16, now, was);
        }
        if (s_shops_on) {
            fprintf(f, "\nShops (number as the game counts them; 0-17 items, 18-35 equipment)\n");
            for (int sh = 0; sh < kBofShops; sh++) {
                fprintf(f, "shop %2d:", sh);
                for (int r = 0; r < 8 && s_shop[sh * 9 + r]; r++) {
                    char name[24];
                    BofRandoItemName(rom, size, BofRandoShopWord(sh, s_shop[sh * 9 + r]), name, sizeof name);
                    fprintf(f, " %s", name);
                }
                fprintf(f, "\n");
            }
        }
        fclose(f);
    }
}

/* ---- the hooks (recomp/bank07.cfg) ----------------------------------------------------------------------- */

enum { kChestHook = 0x87940Fu, kHiddenHook = 0x87A2B1u };
/* Chest record offsets X run below $1000 ($8A:A000 + X + 4 is the item word); 0 = not placed (keep the game's). */
static const uint32_t kChestBase = 0x50000u + 0x2000u;   /* LoROM offset of $8A:A000 */
static uint16_t s_chest_word[0x1000];
static uint16_t s_hidden_word[0x100];

/* $87:940F: the chest's item word is in $00/$01 and A (8-bit) holds its high byte; X is the record offset. */
uint32 BofRandoChestItem(CpuState *cpu, uint32 pc24)
{
    (void)pc24;
    uint16_t w = 0;
    if (BofApChestWord(cpu->X & 0xFFF, &w)) {          /* an Archipelago location: the server gives the item */
        g_ram[0] = (uint8)w;
        g_ram[1] = (uint8)(w >> 8);
        cpu->A = (uint16)((cpu->A & 0xFF00) | (w >> 8));
        return 0;
    }
    w = s_chest_word[cpu->X & 0xFFF];
    if ((!s_active || !w) && !BofDeBalanceChestWord(cpu->X & 0xFFF, &w)) return 0;   /* Definitive balance's gear */
    g_ram[0] = (uint8)w;
    g_ram[1] = (uint8)(w >> 8);
    cpu->A = (uint16)((cpu->A & 0xFF00) | (w >> 8));
    return 0;
}

/* $87:A2B1: $80:D2FA found an untaken hidden spot: $00 = id, $01 = (category << 4) | 1, $04 = its flag. */
uint32 BofRandoHiddenItem(CpuState *cpu, uint32 pc24)
{
    (void)cpu; (void)pc24;
    uint16_t w = 0;
    if (BofApHiddenWord(g_ram[4], &w)) { g_ram[0] = (uint8)w; g_ram[1] = (uint8)(w >> 8); return 0; }
    w = s_hidden_word[g_ram[4]];
    if (!s_active || !w) return 0;
    g_ram[0] = (uint8)w;
    g_ram[1] = (uint8)(w >> 8);
    return 0;
}

int BofRandoShopRow(int shop, int row, uint8_t *id)
{
    if (shop < 0 || shop >= kBofShops || row < 0 || row >= 8) return 0;
    if (!s_active || !s_shops_on) return BofDeBalanceShopId((unsigned)(shop * 9 + row), id);   /* the Definitive balance's stock */
    *id = s_shop[shop * 9 + row];
    return 1;
}

/* Shop stock reads (recomp/bank07.cfg): X = the bank-$A7 address the id was just loaded from. */
uint32 BofRandoShopId(CpuState *cpu, uint32 pc24)
{
    (void)pc24;
    const unsigned at = (unsigned)cpu->X - kBofShopBase;
    if (at >= kBofShopBytes || at % 9 == 8) return 0;
    if (!s_active || !s_shops_on) {   /* not randomized: the Definitive balance's stock, when that is on */
        uint8_t id;
        if (BofDeBalanceShopId(at, &id)) cpu->A = (uint16)((cpu->A & 0xFF00) | id);
        return 0;
    }
    if (getenv("BOF_RANDO_PROBE") && (cpu->A & 0xFF) != s_shop[at])
        fprintf(stderr, "[rando-probe] shop %d row %u at %06X: %02X -> %02X\n", g_ram[0x0E0E], at % 9, pc24, cpu->A & 0xFF, s_shop[at]);
    cpu->A = (uint16)((cpu->A & 0xFF00) | s_shop[at]);
    return 0;
}

/* ---- applying --------------------------------------------------------------------------------------------- */

void BofRandoApply(void)
{
    static int applied;
    if (applied) return;
    applied = 1;
    read_config(&s_cfg);
    if (!s_cfg.enabled) return;
    if (BofApEnabled()) { fprintf(stderr, "[rando] Archipelago is on: it places the items; the randomizer's placement is off\n"); s_cfg.enabled = 0; return; }
    if (!g_snes || !g_snes->cart || !g_snes->cart->rom) { fprintf(stderr, "[rando] no ROM image yet; randomizer off\n"); return; }
    if (s_cfg.new_seed || !s_cfg.seed[0]) {
        random_seed(s_cfg.seed, sizeof s_cfg.seed);
        write_back_seed(s_cfg.seed);
        fprintf(stderr, "[rando] new random seed %s\n", s_cfg.seed);
    }
    Cart *cart = g_snes->cart;
    const uint8_t *rom = cart->rom;
    const size_t size = cart->romImageSize;
    s_n = BofRandoLocate(rom, size, s_locs, kBofRandoMaxLocs);
    if (s_n <= 0) { fprintf(stderr, "[rando] the chest tables are not where the USA ROM has them; randomizer off\n"); return; }
    s_opt = options_of(&s_cfg);
    s_key = BofRandoSeedKey(s_cfg.seed, &s_opt);
    BofRandoHash8(s_key, s_hash);
    const char *lang = BofLangCode();
    if (!strcmp(lang, "en")) snprintf(s_root, sizeof s_root, "saves/rando/%s", s_hash);
    else snprintf(s_root, sizeof s_root, "saves/%s/rando/%s", lang, s_hash);

    s_loaded = load_placement();
    if (!s_loaded) BofRandoGenerate(s_locs, s_n, &s_opt, s_key, s_words);
    s_eligible = s_moved = 0;
    int operands = 0;
    for (int i = 0; i < s_n; i++) {
        const BofRandoLoc *l = &s_locs[i];
        if (!BofRandoEligible(l, &s_opt)) continue;
        s_eligible++;
        const uint16_t w = s_words[i];
        if (w == l->vanilla) continue;
        s_moved++;
        switch (l->kind) {
        case kBofLocChest:    /* the hook finds it by X, the record's offset from $8A:A000 */
            s_chest_word[(l->off - 4 - kChestBase) & 0xFFF] = w;
            break;
        case kBofLocHidden:
            s_hidden_word[l->flag & 0xFF] = w;
            break;
        case kBofLocFish:
            if (snes_mod_operand_set(l->pc24, w)) operands++;
            else fprintf(stderr, "[rando] fishing operand $%06X was refused (build without its mod_operand)\n", (unsigned)l->pc24);
            break;
        }
    }
    if (s_opt.shops) {
        static const uint32 kShopHooks[] = { 0x87F637u, 0x87F753u };
        if (BofRandoShops(rom, size, &s_opt, s_key, s_shop) < 0) fprintf(stderr, "[rando] the shop table is not where the USA ROM has it; shops stay\n");
        else {
            s_shops_on = 1;
            for (size_t i = 0; i < sizeof kShopHooks / sizeof kShopHooks[0]; i++)
                if (!snes_mod_hook_arm(kShopHooks[i], true)) s_shops_on = 0;
            if (!s_shops_on) fprintf(stderr, "[rando] no shop mod_hooks in this build; shops stay\n");
        }
    }
    /* Chests and hidden spots: mod_hooks give the placed word, so the cartridge image is never written and no
     * compiled body is invalidated (writing the tables in memory sent 533 of them to the interpreter). */
    if (!snes_mod_hook_arm(kChestHook, true) || !snes_mod_hook_arm(kHiddenHook, true)) {
        fprintf(stderr, "[rando] no mod_hook at $87:940F/$87:A2B1 in this build; randomizer off\n");
        snes_mod_operand_clear_all();
        return;
    }
    s_active = 1;
    fprintf(stderr, "[rando] seed \"%s\" hash %s preset %s: %d locations, %d changed (%d fishing operands), %s\n",
            s_cfg.seed, s_hash, kPresets[s_cfg.preset], s_eligible, s_moved, operands,
            s_loaded ? "placement loaded from seed.json" : "placement generated");
}

static void hash_text(void *ud, int value, char *out, size_t cap) { (void)ud; (void)value; snprintf(out, cap, "%s", s_hash); }
static void preset_text(void *ud, int value, char *out, size_t cap)
{
    (void)ud; (void)value;
    snprintf(out, cap, "%s", s_cfg.preset == 0 ? "STANDARD" : s_cfg.preset == 1 ? "CHESTS" : s_cfg.preset == 2 ? "EVERYTHING" : "CUSTOM");
}
static int zero_get(void *ud) { (void)ud; return 0; }

void BofRandoOnMachineReady(void)
{
    if (!s_active) return;
    /* armed again here, after the machine exists, like every other hook in this port */
    snes_mod_hook_arm(kChestHook, true);
    snes_mod_hook_arm(kHiddenHook, true);
    if (s_shops_on) {
        static const uint32 kShopHooks[] = { 0x87F637u, 0x87F753u };
        for (size_t i = 0; i < sizeof kShopHooks / sizeof kShopHooks[0]; i++) snes_mod_hook_arm(kShopHooks[i], true);
    }
    write_files(g_snes->cart->rom, g_snes->cart->romImageSize);
    if (!RtlSetSaveBaseRoot(s_root)) fprintf(stderr, "[rando] could not use %s for saves\n", s_root);
    else fprintf(stderr, "[rando] saves in %s\n", s_root);
    SnesRa_SetBlocked("Achievements are off in a randomized game");

    SnesSettingItem it;
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Header;
    it.label = "RANDOMIZER";
    snes_settings_menu_add(&it);
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Info;
    it.label = "SEED";
    it.get = zero_get;
    it.value_text = hash_text;
    it.help = "This seed's hash. The seed, options and spoiler are in its save folder. Change them in the launcher.";
    snes_settings_menu_add(&it);
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Info;
    it.label = "PRESET";
    it.get = zero_get;
    it.value_text = preset_text;
    snes_settings_menu_add(&it);
}

/* ---- test probe ------------------------------------------------------------------------------------------- */

void BofRandoBeforeFrame(void)
{
    static int init, on;
    static uint8_t inv[0x80], flags[0x40], hidden[4];
    static unsigned frame;
    if (!init) {
        init = 1;
        on = getenv("BOF_RANDO_PROBE") != NULL;
        if (on) { memcpy(inv, g_ram + 0x5140, sizeof inv); memcpy(flags, g_ram + 0x5400, sizeof flags); memcpy(hidden, g_ram + 0x54D0, sizeof hidden); }
    }
    frame++;
    if (!on) return;
    static int map = -1, px, py;
    const int here = g_ram[0x0C8E] | g_ram[0x0C8F] << 8;
    const int hx = g_ram[0x0C94] | g_ram[0x0C95] << 8, hy = g_ram[0x0C96] | g_ram[0x0C97] << 8;
    const int jump = abs(hx - px) > 32 || abs(hy - py) > 32;
    px = hx; py = hy;
    if (here != map || jump) {
        /* Test only: BOF_RANDO_PROBE_GOLD=n gives the party n gold on arriving in a new map (shop buy tests). */
        const char *g = getenv("BOF_RANDO_PROBE_GOLD");
        if (g && here != map && map >= 0) {
            const unsigned n = (unsigned)strtoul(g, NULL, 10);
            g_ram[0x5020] = (uint8_t)n; g_ram[0x5021] = (uint8_t)(n >> 8); g_ram[0x5022] = (uint8_t)(n >> 16);
        }
        map = here;
        fprintf(stderr, "[rando-probe] frame %u map %03X at %d,%d\n", frame, here, g_ram[0x0C94] | g_ram[0x0C95] << 8, g_ram[0x0C96] | g_ram[0x0C97] << 8);
    }
    for (int i = 0; i < 0x80; i += 2)
        if (memcmp(inv + i, g_ram + 0x5140 + i, 2)) {
            const uint16_t w = (uint16_t)(g_ram[0x5140 + i] | g_ram[0x5141 + i] << 8);
            char name[24] = "";
            if (g_snes && g_snes->cart) BofRandoItemName(g_snes->cart->rom, g_snes->cart->romImageSize, w, name, sizeof name);
            fprintf(stderr, "[rando-probe] frame %u inventory $7E:%04X = %04X %s (was %02X%02X), hero at %d,%d\n", frame, 0x5140 + i, w, name,
                    inv[i + 1], inv[i], g_ram[0x0C94] | g_ram[0x0C95] << 8, g_ram[0x0C96] | g_ram[0x0C97] << 8);
            memcpy(inv + i, g_ram + 0x5140 + i, 2);
        }
    for (int i = 0; i < 0x40; i++)
        if (flags[i] != g_ram[0x5400 + i]) {
            for (int b = 0; b < 8; b++)
                if ((flags[i] ^ g_ram[0x5400 + i]) & (1 << b))
                    fprintf(stderr, "[rando-probe] frame %u chest flag %d %s\n", frame, i * 8 + b, g_ram[0x5400 + i] & (1 << b) ? "set" : "cleared");
            flags[i] = g_ram[0x5400 + i];
        }
    static uint32_t gold = 0xFFFFFFFFu;
    const uint32_t g = g_ram[0x5020] | g_ram[0x5021] << 8 | (uint32_t)g_ram[0x5022] << 16;
    if (g != gold) {
        if (gold != 0xFFFFFFFFu) fprintf(stderr, "[rando-probe] frame %u gold %u -> %u\n", frame, (unsigned)gold, (unsigned)g);
        gold = g;
    }
    for (int i = 0; i < 4; i++)
        if (hidden[i] != g_ram[0x54D0 + i]) {
            fprintf(stderr, "[rando-probe] frame %u hidden flags $7E:%04X %02X -> %02X\n", frame, 0x54D0 + i, hidden[i], g_ram[0x54D0 + i]);
            hidden[i] = g_ram[0x54D0 + i];
        }
}
