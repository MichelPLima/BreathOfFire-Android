/*
 * Breath of Fire: languages from the player's own translation patch.
 *
 * Nothing translated ships with the game. The player puts a fan translation's IPS file in `languages/` beside
 * the executable. At boot the patch is applied to a private copy of the USA ROM (the file on disk is never
 * written), the result is identified by its SHA-256 against the pinned table below, and only the patch's DATA
 * changes are copied into the in-memory cartridge: dialogue, its pointer table and dictionary, name tables,
 * the font. Its code changes are left out, so every compiled routine stays the one that was verified, and the
 * engine is asked to confirm that (snes_image_edit_is_data_only) before anything is committed.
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
} BofLanguage;

/* The internal header ($7FC0-$7FFF) is never taken: a translation's title or checksum is not data the game
 * reads, and the engine treats header edits as program changes. */
#define BOF_SKIP_HEADER { 0x7FC0, 0x8000, "internal header" }

static const BofRange kSkipBr[] = { BOF_SKIP_HEADER };
/* Spanish retargets two calls of the graphics loader, `JSL $80:8EAE` at $80:9B07 and $80:9C30, to its own
 * routine at $AF:9800, which loads redrawn Yes/No, Run and End buttons. Those are code: left out, so the buttons
 * stay English. Its routine and tiles in free space at $AF are copied but never reached. */
static const BofRange kSkipEs[] = { BOF_SKIP_HEADER,
    { 0x1B08, 0x1B0B, "JSL operand at $80:9B07" }, { 0x1C31, 0x1C34, "JSL operand at $80:9C30" } };

static const BofLanguage kLanguages[] = {
    { "pt-BR", "Portugues (Brasil)", "Hexagon Traducoes, v1.1", 0,
      "c5aca4ca1266e450201cfb84531af2a151364156ed4e6fafc3d06dd14c2ed508",
      kSkipBr, (int)(sizeof kSkipBr / sizeof kSkipBr[0]) },
    { "es", "Espanol", "Vegetal Translations, v1.3", 1,
      "2e2fa9741e5e3bf1ef83817a01967962afb3a88fa935d08f0b30e6b824d103c4",
      kSkipEs, (int)(sizeof kSkipEs / sizeof kSkipEs[0]) },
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
    int ok = cp_patch_apply(src, src_size, patch, patch_size, &out, &size, err, sizeof err);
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
    snprintf(pattern, sizeof pattern, "%s\\*.ips", dir);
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
        if (n < 4 || strcmp(ent->d_name + n - 4, ".ips")) continue;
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
    return 0;
}

void BofLangApply(void)
{
    if (g_applied) return;
    g_applied = 1;
    char buf[64];
    const char *code = wanted_code(buf, sizeof buf);
    if (!strcmp(code, "en")) return;
    const BofLanguage *lang = NULL;
    for (int i = 0; i < kLanguageCount; ++i)
        if (!strcmp(kLanguages[i].code, code)) lang = &kLanguages[i];
    if (!lang) { set_status("unknown language '%s'; playing in English", code, NULL); return; }
    if (!g_stock || !g_snes || !g_snes->cart || !g_snes->cart->rom) {
        set_status("%s: no ROM image yet; playing in English", lang->name, NULL);
        return;
    }
    size_t size = 0;
    uint8_t *image = find_language_image(lang, &size);
    if (!image) {
        set_status("%s: no matching patch in languages/ (%s); playing in English", lang->name, lang->credit);
        return;
    }
    /* Called from the title's initialization, inside SnesInit and before the reset: no guest code has run.
     * The bytes go straight into the loaded image and the engine selects the native bodies again against it,
     * so any body that depends on a changed byte runs on the interpreter instead (docs
     * NATIVE_SOURCE_DEPENDENCIES.md, "Applying a plan"). */
    Cart *cart = g_snes->cart;
    size_t n = cart->romImageSize < size ? cart->romImageSize : size;
    size_t taken = 0;
    for (size_t i = 0; i < n; ++i)
        if (cart->rom[i] != image[i] && !skipped(lang, i)) { cart->rom[i] = image[i]; ++taken; }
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
