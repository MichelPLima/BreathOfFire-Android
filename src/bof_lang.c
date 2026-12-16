/*
 * Breath of Fire: languages from the player's own translation patch.
 *
 * Nothing translated ships with the game. The player puts a fan translation's IPS file in `languages/` beside
 * the executable. At boot the patch is applied to a private copy of the USA ROM (the file on disk is never
 * written), the result is identified by its SHA-256 against the pinned table below, and only the patch's DATA
 * changes are copied into the in-memory cartridge: dialogue, its pointer table and dictionary, name tables,
 * the font, and for French and Italian the 2 MB expansion. Its code changes are left out. Where a translation
 * repoints the text engine, it does so through immediate operands declared `mod_operand`, set at run time to
 * the values in the player's patched image, so those routines stay compiled. The install runs during the
 * title's initialization; the engine then reselects native bodies against the loaded image, so a body that
 * depends on a changed byte moves to the interpreter (snesrecomp docs/NATIVE_SOURCE_DEPENDENCIES.md).
 *
 * The language is picked by BOF_LANG, else by `language.txt` in the data folder (one code), else English.
 * An unknown, missing or refused language falls back to English with one line on stderr saying why.
 */
#include "bof_lang.h"

#include "common_cpu_infra.h"
#include "content_pack.h"
#include "host_paths.h"
#include "program_sources.h"
#include "program_module.h"
#include "mod_operand.h"
#include "common_rtl.h"
#include "snes_settings_menu.h"
#include "achievements/snes_ra.h"
#include "sha256.h"
#include "snes/snes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif

typedef struct BofRange { uint32_t off, end; const char *why; } BofRange;

typedef struct BofLanguage {
    const char *code;          /* BOF_LANG / language.txt value */
    const char *name;          /* shown to the player */
    const char *credit;        /* the translators, as their readme gives them */
    int headered;              /* the patch was made against a ROM with a 512-byte copier header */
    const char *out_sha256;    /* SHA-256 of the correctly patched, headerless image */
    const BofRange *skip;      /* changed bytes that are not taken (code, header) */
    int skip_count;
    int expanded;              /* the patch fills the 2 MB expansion ($B0-$BF); copied as it is */
    /* Rebuild tables the translation moved through long addresses (not switchable operands) back where the
     * stock code reads them; NULL when none. `rom` is the loaded image, `image` the patched one. */
    void (*relocate)(uint8_t *rom, size_t rom_size, const uint8_t *image, size_t image_size);
    /* The translation replaces parts of the text engine with its own code: every changed byte is taken (header
     * aside) and no operand is switched. The engine runs each touched routine on the interpreter. */
    int takes_code;
} BofLanguage;

/* Immediate operands a translation may repoint, declared `mod_operand` in recomp/bank00/03/07.cfg so the
 * routines stay compiled. The value comes from the player's patched image, never from this file; the
 * instruction's bytes are never copied into the loaded image. `len` is the operand width in bytes. */
typedef struct BofOperand { uint32_t pc24; uint8_t len; } BofOperand;
static const BofOperand kOperands[] = {
    { 0x80B4F3, 1 }, { 0x80B4F5, 2 }, { 0x80B4FA, 1 },   /* LDA #high bank, CPX #split, LDA #low bank */
    { 0x80B5C0, 1 }, { 0x80B5C2, 2 }, { 0x80B5C7, 1 },   /* LDX, CMP, LDX */
    { 0x80BBE1, 1 }, { 0x80BBE3, 2 }, { 0x80BBE8, 1 },
    { 0x83D5A9, 1 },                                     /* LDA #bank */
    { 0x87B4F7, 2 }, { 0x87B500, 2 }, { 0x87B509, 2 }, { 0x87B512, 2 }, { 0x87B527, 2 },  /* LDY #label */
};
enum { kOperandCount = (int)(sizeof kOperands / sizeof kOperands[0]) };

static uint32_t lorom_offset(uint32_t pc24) { return ((pc24 >> 16) & 0x7F) * 0x8000u + (pc24 & 0x7FFF); }

/* The internal header ($7FC0-$7FFF) is never taken: a translation's title or checksum is not data the game
 * reads, and the engine treats header edits as program changes. */
#define BOF_SKIP_HEADER { 0x7FC0, 0x8000, "internal header" }

static const BofRange kSkipBr[] = { BOF_SKIP_HEADER };
/* Spanish retargets two calls of the graphics loader, `JSL $80:8EAE` at $80:9B07 and $80:9C30, to its own
 * routine at $AF:9800, which loads redrawn Yes/No, Run and End buttons. Those are code: left out, so the buttons
 * stay English. Its routine and tiles in free space at $AF are copied but never reached. */
static const BofRange kSkipEs[] = { BOF_SKIP_HEADER,
    { 0x1B08, 0x1B0B, "JSL operand at $80:9B07" }, { 0x1C31, 0x1C34, "JSL operand at $80:9C30" } };

/* French moves the dialogue to $B0-$B3 and repoints the text banks and split through the operands above. Its
 * reset vector is patched to `JML $B4:8000` for an added intro screen: code, left out (the game starts as
 * usual; the intro code in the expansion is copied but never reached). */
static const BofRange kSkipFr[] = { BOF_SKIP_HEADER, { 0x0000, 0x0005, "reset hook JML $B4:8000" } };

/* Italian (A and B share all code and layout) moves the dialogue to $B2/$B4 (banks through the operands above),
 * the pointer table from $8E:F000 to $B1:8000 and the dictionary from $8C:B400 to $B0:8000, both through the
 * long address of an `LDA long,X`, plus the dictionary's `ADC #base` and `LDA #bank`. Those instructions are
 * left stock (skipped below) and relocate_it rebuilds both tables where the stock code reads them. Its three
 * retargeted calls of the graphics loader (translated title graphics) are code, left out. */
static const BofRange kSkipIt[] = { BOF_SKIP_HEADER,
    { 0x34F0, 0x3520, "text lookup 1 ($80:B4F0)" }, { 0x35BE, 0x35E0, "text lookup 2 ($80:B5BE)" },
    { 0x3970, 0x39A0, "dictionary lookup ($80:B970)" }, { 0x3BE0, 0x3C00, "text lookup 3 ($80:BBE0)" },
    { 0x1D5A9, 0x1D5C0, "text lookup 4 ($83:D5A9)" }, { 0x3D027, 0x3D02A, "JSL operand at $87:D026" },
    { 0x75AB, 0x75AE, "JSL operand at $80:F5AA" }, { 0xA6F92, 0xA6F95, "JSL operand at $94:EF91" } };

enum { kTableAt = 0x77000, kTableBytes = 0xE00,      /* $8E:F000, 0x700 16-bit message pointers */
       kDictAt = 0x63400, kDictTable = 0x200,        /* $8C:B400, 256 16-bit word offsets */
       kWordsAt = 0x60000, kWordsEnd = 0x63400 };    /* $8C:8000: block A, emptied by Italian */

static void relocate_it(uint8_t *rom, size_t rom_size, const uint8_t *image, size_t image_size)
{
    const size_t table = 0x188000, dict = 0x180000;   /* $B1:8000, $B0:8000 in the patched image */
    if (image_size < table + kTableBytes || rom_size < kTableAt + kTableBytes) return;
    memcpy(rom + kTableAt, image + table, kTableBytes);
    /* Dictionary: offsets are relative to the table's own start; the words follow it. Words go to $8C:8000,
     * and each offset becomes new address - $B400 (the stock ADC #$B400, 16-bit, carry clear). */
    size_t words_end = dict + kDictTable;
    for (int i = 0; i < 256; ++i) {
        size_t w = dict + (image[dict + 2 * i] | (image[dict + 2 * i + 1] << 8));
        if (w >= words_end && w < dict + 0x8000) {
            size_t len = (size_t)image[w] + 1;          /* length-prefixed */
            if (w + len > words_end) words_end = w + len;
        }
    }
    size_t words = words_end - (dict + kDictTable);
    if (words > kWordsEnd - kWordsAt) { fprintf(stderr, "[lang] dictionary too large to relocate\n"); return; }
    memcpy(rom + kWordsAt, image + dict + kDictTable, words);
    for (int i = 0; i < 256; ++i) {
        uint16_t off = image[dict + 2 * i] | (image[dict + 2 * i + 1] << 8);
        uint16_t addr = (uint16_t)(0x8000 + (off - kDictTable));
        uint16_t v = (uint16_t)(addr - 0xB400);
        rom[kDictAt + 2 * i] = (uint8_t)v;
        rom[kDictAt + 2 * i + 1] = (uint8_t)(v >> 8);
    }
}

/* German replaces the text engine with a variable-width font: its code at $B0:8000 and up, reached through
 * jumps patched into the stock text routines. It needs a 3 MB cartridge (BofLangPrepareRom). */
static const BofRange kSkipDe[] = { BOF_SKIP_HEADER };

static const BofLanguage kLanguages[] = {
    { "pt-BR", "Portugues (Brasil)", "Hexagon Traducoes, v1.1", 0,
      "c5aca4ca1266e450201cfb84531af2a151364156ed4e6fafc3d06dd14c2ed508",
      kSkipBr, (int)(sizeof kSkipBr / sizeof kSkipBr[0]), 0, NULL, 0 },
    { "fr", "Francais", "Terminus Traduction, pre-final", 0,
      "7447c91d804fddabb80f4bae4247d012d5aabe5b679e3914fa3516c264decad1",
      kSkipFr, (int)(sizeof kSkipFr / sizeof kSkipFr[0]), 1, NULL, 0 },
    { "it", "Italiano", "Clomax, v1.0 A (everything translated)", 0,
      "9141f9ff1e3c4dabf5124dda63467fcaab872d83a5ad830a715ce6301002c1a2",
      kSkipIt, (int)(sizeof kSkipIt / sizeof kSkipIt[0]), 1, relocate_it, 0 },
    { "it-b", "Italiano (nomi in inglese)", "Clomax, v1.0 B (item, spell and enemy names in English)", 0,
      "d8a8c8ad0a8806a4d7c724493b3474688afc1a1215af6b94ca9de0748e4793a0",
      kSkipIt, (int)(sizeof kSkipIt / sizeof kSkipIt[0]), 1, relocate_it, 0 },
    { "es", "Espanol", "Vegetal Translations, v1.3", 1,
      "2e2fa9741e5e3bf1ef83817a01967962afb3a88fa935d08f0b30e6b824d103c4",
      kSkipEs, (int)(sizeof kSkipEs / sizeof kSkipEs[0]), 0, NULL, 0 },
    { "de", "Deutsch", "snes-projects.de, v1.10", 0,
      "e7b1b9d2e70654e8c37de2ff43c23f48e5b11a3325e4d78a040770da8c375e91",
      kSkipDe, (int)(sizeof kSkipDe / sizeof kSkipDe[0]), 1, NULL, 1 },
};
enum { kLanguageCount = (int)(sizeof kLanguages / sizeof kLanguages[0]) };

static uint8_t *g_stock;            /* the USA ROM as read, before anything touched it */
static size_t g_stock_size;
static const BofLanguage *g_active; /* NULL: English */
static int g_applied;
static char g_status[256] = "English";

void BofLangOnRomLoaded(const uint8_t *rom, size_t size)
{
    free(g_stock);
    g_stock = (uint8_t *)malloc(size);
    g_stock_size = g_stock ? size : 0;
    if (g_stock) memcpy(g_stock, rom, size);
}

static void set_status(const char *fmt, const char *a, const char *b)
{
    snprintf(g_status, sizeof g_status, fmt, a ? a : "", b ? b : "");
    fprintf(stderr, "[lang] %s\n", g_status);
}

static const char *wanted_code(char *buf, size_t cap)
{
    const char *env = getenv("BOF_LANG");
    if (env && *env) return env;
    char path[1024];
    if (!snesrecomp_exe_dir_path("language.txt", path, sizeof path)) return "en";
    FILE *f = fopen(path, "rb");
    if (!f) return "en";
    size_t n = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[n] = 0;
    for (char *p = buf; *p; ++p)
        if (*p == '\r' || *p == '\n' || *p == ' ' || *p == '\t') { *p = 0; break; }
    return *buf ? buf : "en";
}

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *data = n > 0 && n < (16 << 20) ? (uint8_t *)malloc((size_t)n) : NULL;
    if (data && fread(data, 1, (size_t)n, f) != (size_t)n) { free(data); data = NULL; }
    fclose(f);
    *size = data ? (size_t)n : 0;
    return data;
}

/* UPS (byuu's format; the engine reads IPS and BPS): sizes, then XOR runs after skips; CRC32s at the end. The
 * result is checked against the pinned SHA-256 by the caller, so the CRCs are not checked here. */
static int ups_number(const uint8_t *p, size_t n, size_t *i, uint64_t *out)
{
    uint64_t v = 0, shift = 1;
    while (*i < n) {
        uint8_t b = p[(*i)++];
        v += (b & 0x7F) * shift;
        if (b & 0x80) { *out = v; return 1; }
        shift <<= 7;
        v += shift;
        if (shift > ((uint64_t)1 << 42)) return 0;
    }
    return 0;
}
static uint8_t *ups_apply(const uint8_t *src, size_t src_size, const uint8_t *p, size_t n, size_t *out_size)
{
    size_t i = 4;
    uint64_t in_size, size;
    if (n < 16 || memcmp(p, "UPS1", 4) || !ups_number(p, n - 12, &i, &in_size) ||
        !ups_number(p, n - 12, &i, &size) || in_size != src_size || size == 0 || size > (64u << 20)) return NULL;
    uint8_t *out = (uint8_t *)calloc(1, (size_t)size);
    if (!out) return NULL;
    memcpy(out, src, src_size < size ? src_size : (size_t)size);
    size_t at = 0;
    while (i < n - 12) {
        uint64_t skip;
        if (!ups_number(p, n - 12, &i, &skip)) { free(out); return NULL; }
        at += (size_t)skip;
        for (;;) {
            if (i >= n - 12) { free(out); return NULL; }
            uint8_t b = p[i++];
            if (at < size) out[at] ^= b;
            ++at;
            if (!b) break;
        }
    }
    *out_size = (size_t)size;
    return out;
}

/* Apply `patch` for `lang` to a copy of the stock image; NULL unless the result has the pinned hash. */
static uint8_t *patched_image(const BofLanguage *lang, const uint8_t *patch, size_t patch_size, size_t *out_size)
{
    size_t src_size = g_stock_size + (lang->headered ? 0x200 : 0);
    uint8_t *src = (uint8_t *)calloc(1, src_size);
    if (!src) return NULL;
    memcpy(src + (lang->headered ? 0x200 : 0), g_stock, g_stock_size);
    uint8_t *out = NULL;
    size_t size = 0;
    char err[128];
    int ok = patch_size >= 4 && !memcmp(patch, "UPS1", 4)
        ? (out = ups_apply(src, src_size, patch, patch_size, &size)) != NULL
        : cp_patch_apply(src, src_size, patch, patch_size, &out, &size, err, sizeof err);
    free(src);
    if (!ok) return NULL;
    if (lang->headered) {
        if (size < 0x200) { free(out); return NULL; }
        memmove(out, out + 0x200, size - 0x200);
        size -= 0x200;
    }
    uint8_t digest[32], want[32];
    sha256_compute(out, size, digest);
    if (!cp_hash_parse(lang->out_sha256, want) || memcmp(digest, want, 32)) { free(out); return NULL; }
    *out_size = size;
    return out;
}

/* Every *.ips in languages/; the first that yields `lang`'s pinned image wins. */
static uint8_t *find_language_image(const BofLanguage *lang, size_t *out_size)
{
    char dir[1024];
    if (!snesrecomp_install_dir_path("languages", dir, sizeof dir)) return NULL;
    uint8_t *found = NULL;
#ifdef _WIN32
    char pattern[1100];
    snprintf(pattern, sizeof pattern, "%s\\*.?ps", dir);   /* .ips and .ups */
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    do {
        char path[1400];
        snprintf(path, sizeof path, "%s\\%s", dir, fd.cFileName);
#else
    DIR *d = opendir(dir);
    if (!d) return NULL;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        size_t n = strlen(ent->d_name);
        if (n < 4 || (strcmp(ent->d_name + n - 4, ".ips") && strcmp(ent->d_name + n - 4, ".ups"))) continue;
        char path[1400];
        snprintf(path, sizeof path, "%s/%s", dir, ent->d_name);
#endif
        size_t patch_size = 0;
        uint8_t *patch = read_file(path, &patch_size);
        if (patch) {
            found = patched_image(lang, patch, patch_size, out_size);
            free(patch);
        }
#ifdef _WIN32
    } while (!found && FindNextFileA(h, &fd));
    FindClose(h);
#else
        if (found) break;
    }
    closedir(d);
#endif
    return found;
}

static int skipped(const BofLanguage *lang, size_t off)
{
    for (int i = 0; i < lang->skip_count; ++i)
        if (off >= lang->skip[i].off && off < lang->skip[i].end) return 1;
    for (int i = 0; i < kOperandCount && !lang->takes_code; ++i) {
        uint32_t at = lorom_offset(kOperands[i].pc24);
        if (off >= at && off <= at + kOperands[i].len) return 1;   /* opcode and operand */
    }
    return 0;
}

/* Set every declared operand the patched image changes; returns how many. */
static int set_operands(const uint8_t *image, size_t size)
{
    int set = 0;
    for (int i = 0; i < kOperandCount; ++i) {
        uint32_t at = lorom_offset(kOperands[i].pc24) + 1;
        if (at + kOperands[i].len > size || at + kOperands[i].len > g_stock_size) continue;
        if (!memcmp(image + at, g_stock + at, kOperands[i].len)) continue;
        uint16_t v = image[at] | (kOperands[i].len > 1 ? (uint16_t)(image[at + 1] << 8) : 0);
        if (snes_mod_operand_set(kOperands[i].pc24, v)) ++set;
        else fprintf(stderr, "[lang] operand at $%06X was refused\n", (unsigned)kOperands[i].pc24);
    }
    return set;
}

static const BofLanguage *wanted_language(void)
{
    char buf[64];
    const char *code = wanted_code(buf, sizeof buf);
    if (!strcmp(code, "en")) return NULL;
    for (int i = 0; i < kLanguageCount; ++i)
        if (!strcmp(kLanguages[i].code, code)) return &kLanguages[i];
    set_status("unknown language '%s'; playing in English", code, NULL);
    return NULL;
}

static uint8_t *g_prepared;          /* the patched image found by BofLangPrepareRom, for BofLangApply */
static size_t g_prepared_size;
static const BofLanguage *g_prepared_lang;

int BofLangPrepareRom(uint8_t **rom, size_t *size, const char *path)
{
    (void)path;
    const BofLanguage *lang = wanted_language();
    if (!lang || !g_stock) return 1;
    g_prepared = find_language_image(lang, &g_prepared_size);
    g_prepared_lang = g_prepared ? lang : NULL;
    /* A translation larger than the 2 MB the 1.5 MB image is padded to (German: 3 MB) needs a larger cartridge:
     * grow the image, zero-filled; BofLangApply copies the translation in. */
    if (g_prepared && g_prepared_size > 0x200000 && g_prepared_size > *size) {
        uint8_t *grown = (uint8_t *)realloc(*rom, g_prepared_size);
        if (!grown) return 1;
        memset(grown + *size, 0, g_prepared_size - *size);
        *rom = grown;
        *size = g_prepared_size;
    }
    return 1;
}

void BofLangApply(void)
{
    if (g_applied) return;
    g_applied = 1;
    const BofLanguage *lang = wanted_language();
    if (!lang) return;
    if (!g_stock || !g_snes || !g_snes->cart || !g_snes->cart->rom) {
        set_status("%s: no ROM image yet; playing in English", lang->name, NULL);
        return;
    }
    size_t size = 0;
    uint8_t *image = NULL;
    if (g_prepared_lang == lang) { image = g_prepared; size = g_prepared_size; g_prepared = NULL; }
    else image = find_language_image(lang, &size);
    if (!image) {
        set_status("%s: no matching patch in languages/ (%s); playing in English", lang->name, lang->credit);
        return;
    }
    /* Called from the title's initialization, inside SnesInit and before the reset: no guest code has run.
     * The bytes go straight into the loaded image and the engine selects the native bodies again against it,
     * so any body that depends on a changed byte runs on the interpreter instead (docs
     * NATIVE_SOURCE_DEPENDENCIES.md, "Applying a plan"). */
    Cart *cart = g_snes->cart;
    size_t n = g_stock_size < size ? g_stock_size : size;
    size_t taken = 0;
    for (size_t i = 0; i < n; ++i)
        if (cart->rom[i] != image[i] && !skipped(lang, i)) { cart->rom[i] = image[i]; ++taken; }
    /* The expansion: the loaded 1.5 MB image is already padded to 2 MB in memory (a mirror of $A0-$A7 that the
     * game never reads, since a real 2 MB cartridge has the translation there). */
    if (lang->expanded && size > g_stock_size && cart->romSize >= size) {
        memcpy(cart->rom + g_stock_size, image + g_stock_size, size - g_stock_size);
        taken += size - g_stock_size;
    } else if (lang->expanded && size > g_stock_size) {
        fprintf(stderr, "[lang] the cartridge is too small for %s\n", lang->name);
    }
    if (lang->relocate) lang->relocate(cart->rom, cart->romImageSize, image, size);
    int operands = lang->takes_code ? 0 : set_operands(image, size);
    fprintf(stderr, "[lang] operands set: %d\n", operands);
    free(image);
    snes_program_sources_apply(snes_program_module_active(), cart->rom, cart->romImageSize, "language");
    fprintf(stderr, "[lang] native bodies invalidated by the language: %u\n", snes_program_sources_invalidated());
    g_active = lang;
    char bytes[32];
    snprintf(bytes, sizeof bytes, "%zu", taken);
    set_status("%s (%s bytes of data)", lang->name, bytes);
}

const char *BofLangCode(void) { return g_active ? g_active->code : "en"; }
const char *BofLangStatus(void) { return g_status; }

/* ---- After the machine exists (host hook on_machine_ready) ---------------------------------------------- */

extern void MkDir(const char *path);   /* desktop host */

/* Choices for the settings row: English, then every language this build knows, in kLanguages order. */
static const char *g_choice_labels[1 + kLanguageCount];
static char g_choice_text[1 + kLanguageCount][48];

static int choice_of(const char *code)
{
    for (int i = 0; i < kLanguageCount; ++i)
        if (!strcmp(code, kLanguages[i].code)) return 1 + i;
    return 0;
}
static int lang_get(void *ud) { (void)ud; char buf[32]; return choice_of(wanted_code(buf, sizeof buf)); }
static int lang_running(void *ud) { (void)ud; return choice_of(BofLangCode()); }
static void lang_set(void *ud, int value)
{
    (void)ud;
    char path[1024];
    if (value < 0 || value > kLanguageCount || !snesrecomp_exe_dir_path("language.txt", path, sizeof path)) return;
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "[lang] cannot write %s\n", path); return; }
    fputs(value ? kLanguages[value - 1].code : "en", f);
    fclose(f);
}

void BofLangOnMachineReady(void)
{
    /* Saves: a translation stores names and text in its own letter codes, so each language keeps its own
     * battery save and save states (saves/<code>/). English stays in saves/ as before. */
    if (g_active) {
        char root[64];
        snprintf(root, sizeof root, "saves/%s", g_active->code);
        MkDir("saves");
        MkDir(root);
        if (!RtlSetSaveBaseRoot(root)) fprintf(stderr, "[lang] could not use %s for saves\n", root);
        /* Achievements are defined against the English game; a translation changes the text in memory they
         * may read. Off for this session, with the reason shown. */
        static char reason[128];
        snprintf(reason, sizeof reason, "Achievements need the English game (playing in %s)", g_active->name);
        SnesRa_SetBlocked(reason);
    }

    for (int i = 0; i <= kLanguageCount; ++i) {
        const char *name = i ? kLanguages[i - 1].name : "English";
        size_t n = 0;
        for (; name[n] && n + 1 < sizeof g_choice_text[i]; ++n)
            g_choice_text[i][n] = (char)(name[n] >= 'a' && name[n] <= 'z' ? name[n] - 32 : name[n]);
        g_choice_text[i][n] = 0;
        g_choice_labels[i] = g_choice_text[i];
    }
    SnesSettingItem it;
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Header;
    it.label = "GAME";
    snes_settings_menu_add(&it);
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Choice;
    it.label = "LANGUAGE";
    it.choices = g_choice_labels;
    it.count = 1 + kLanguageCount;
    it.get = lang_get;
    it.set = lang_set;
    it.running = lang_running;
    it.restart = 1;
    it.help = "Needs its patch in the languages folder. Own saves per language.";
    snes_settings_menu_add(&it);
}
