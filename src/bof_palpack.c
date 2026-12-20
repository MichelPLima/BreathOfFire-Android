/* Palette packs (M21): human-made recolours of characters and enemies, applied to the picture only.
 *
 * A pack is a text file in the data folder's packs/ folder (packs/<name>.txt). Each line replaces one 16-colour
 * palette of the SNES colour memory (CGRAM): its slot (0-7 backgrounds, 8-15 sprites) and a content hash of the
 * ORIGINAL 16 colours, so a line only ever recolours the palette it was made from, whatever else the game loads
 * into that slot. docs/PALETTE_PACKS.md has the format and an example; no pack ships with the game.
 *
 * Display time only. The frame is drawn by the beam driver's replay loop (beam_frame_driver.c), which this file
 * repeats line for line with one addition: just before each line is drawn, every pack line whose slot holds the
 * hashed palette at that moment has its colours put in the PPU's colour memory, and right after the line (and
 * the widescreen observer, which may draw it again) they are taken out again; a colour the game's own mid-frame
 * write changed in between is left alone. After the frame the whole colour memory is put back to what it was
 * before the draw, byte for byte. So WRAM, CGRAM as the game, save states, rewind, run-ahead and netplay see it,
 * are never changed: only the pixels are. Run-ahead's hidden frames draw nothing and are left to the driver.
 *
 * Choice: palette_pack.txt beside the game ("off" or a pack name); launcher row "Palette pack" and in-game row
 * PALETTE PACK (applies at once). SAVE PALETTES writes packs/palettes-<frame>.txt: every palette on screen with
 * its slot and hash, as commented lines to copy into a pack.
 *
 * Tests: BOF_PALPACK=<name> picks a pack for this run (not saved); BOF_PALPACK_DUMP=<frame> writes the palette
 * file at that frame; BOF_PALPACK_LOG=1 logs each pack line the first time it matches. */
#include "bof_palpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#define _stricmp strcasecmp
#endif

#include "beam_frame_driver.h"
#include "common_rtl.h"
#include "common_cpu_infra.h"
#include "host_paths.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "snes_settings_menu.h"

extern int snes_frame_counter;

enum { kMaxLines = 512, kMaxPacks = 24 };

typedef struct PalLine {
    uint8_t slot;
    uint32_t hash;
    uint16_t col[16];
    uint16_t keep;   /* bit i: keep the original colour i ('-') */
    uint8_t logged;
} PalLine;

static PalLine s_lines[kMaxLines];
static int s_nlines;
static uint16_t s_slot_mask;          /* slots any line names */

static char s_names[kMaxPacks][64];   /* [0] = "off" */
static const char *s_choice[kMaxPacks];
static char s_choice_buf[kMaxPacks][40];
static int s_npacks, s_pick;
static int s_log;
static long s_dump_at = -1;

uint32_t BofPalPackHash(const uint16_t *pal16)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < 16; i++) {
        const uint16_t c = pal16[i] & 0x7FFF;
        h = (h ^ (c & 0xFF)) * 16777619u;
        h = (h ^ (c >> 8)) * 16777619u;
    }
    return h;
}

/* ---- loading ---- */

static int pack_path(const char *name, char *out, size_t cap)
{
    char leaf[128];
    snprintf(leaf, sizeof leaf, "packs/%s.txt", name);
    return snesrecomp_exe_dir_path(leaf, out, cap);
}

static void load_pack(const char *name)
{
    s_nlines = 0;
    s_slot_mask = 0;
    if (!name || !strcmp(name, "off")) return;
    char path[1024];
    if (!pack_path(name, path, sizeof path)) return;
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "[palpack] no pack %s\n", path); return; }
    char line[512];
    int n = 0, bad = 0;
    while (fgets(line, sizeof line, f)) {
        n++;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\r' || *p == '\n' || !*p) continue;
        if (!strncmp(p, "name:", 5) || !strncmp(p, "author:", 7)) continue;
        PalLine L;
        memset(&L, 0, sizeof L);
        unsigned slot = 0, hash = 0;
        int used = 0;
        if (sscanf(p, "slot %u %x%n", &slot, &hash, &used) < 2 || slot > 15) { bad++; fprintf(stderr, "[palpack] %s line %d: not \"slot N HASH colours\"\n", name, n); continue; }
        p += used;
        int k = 0;
        for (; k < 16; k++) {
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '-') { L.keep |= (uint16_t)(1u << k); p++; continue; }
            char *end;
            const unsigned long v = strtoul(p, &end, 16);
            if (end == p || v > 0x7FFF) break;
            L.col[k] = (uint16_t)v;
            p = end;
        }
        if (k != 16) { bad++; fprintf(stderr, "[palpack] %s line %d: wants 16 colours (4 hex digits, 0000-7FFF, or -)\n", name, n); continue; }
        if (s_nlines >= kMaxLines) break;
        L.slot = (uint8_t)slot;
        L.hash = hash;
        s_lines[s_nlines++] = L;
        s_slot_mask |= (uint16_t)(1u << slot);
    }
    fclose(f);
    fprintf(stderr, "[palpack] pack %s: %d palette line%s%s\n", name, s_nlines, s_nlines == 1 ? "" : "s", bad ? " (some lines skipped)" : "");
}

static void scan_packs(void)
{
    s_npacks = 1;
    snprintf(s_names[0], sizeof s_names[0], "off");
    char dir[1024];
    if (!snesrecomp_exe_dir_path("packs", dir, sizeof dir)) return;
#ifdef _WIN32
    char pat[1100];
    snprintf(pat, sizeof pat, "%s\\*.txt", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || s_npacks >= kMaxPacks) continue;
            const size_t n = strlen(fd.cFileName);
            if (n < 5 || n - 4 >= sizeof s_names[0]) continue;
            memcpy(s_names[s_npacks], fd.cFileName, n - 4);
            s_names[s_npacks][n - 4] = 0;
            if (!strncmp(s_names[s_npacks], "palettes-", 9)) continue;   /* SAVE PALETTES output, not a pack */
            s_npacks++;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL && s_npacks < kMaxPacks) {
            const size_t n = strlen(e->d_name);
            if (n < 5 || strcmp(e->d_name + n - 4, ".txt") || n - 4 >= sizeof s_names[0]) continue;
            memcpy(s_names[s_npacks], e->d_name, n - 4);
            s_names[s_npacks][n - 4] = 0;
            if (!strncmp(s_names[s_npacks], "palettes-", 9)) continue;
            s_npacks++;
        }
        closedir(d);
    }
#endif
    for (int a = 1; a < s_npacks; a++)
        for (int b = a + 1; b < s_npacks; b++)
            if (_stricmp(s_names[a], s_names[b]) > 0) { char t[64]; memcpy(t, s_names[a], 64); memcpy(s_names[a], s_names[b], 64); memcpy(s_names[b], t, 64); }
}

/* ---- the draw ---- */

static uint16_t s_written[256];    /* what we wrote into each colour this line */
static uint16_t s_saved[256];      /* the game's colour under it */
static uint8_t s_have[256];

static void undo_line(Ppu *ppu)
{
    for (int i = 0; i < 256; i++) {
        if (!s_have[i]) continue;
        if (ppu->cgram[i] == s_written[i]) ppu->cgram[i] = s_saved[i];   /* else the game wrote it since: keep that */
        s_have[i] = 0;
    }
}

static void apply_line(Ppu *ppu, int line)
{
    for (int slot = 0; slot < 16; slot++) {
        if (!(s_slot_mask & (1u << slot))) continue;
        uint16_t *pal = &ppu->cgram[slot * 16];
        const uint32_t h = BofPalPackHash(pal);
        for (int i = 0; i < s_nlines; i++) {
            PalLine *L = &s_lines[i];
            if (L->slot != slot || L->hash != h) continue;
            if (s_log && !L->logged) {
                L->logged = 1;
                fprintf(stderr, "[palpack] slot %d hash %08X matched at frame %d line %d\n", slot, (unsigned)h, snes_frame_counter, line);
            }
            for (int c = 0; c < 16; c++) {
                if (L->keep & (1u << c)) continue;
                const int ci = slot * 16 + c;
                s_saved[ci] = pal[c];
                s_written[ci] = L->col[c];
                s_have[ci] = 1;
                pal[c] = L->col[c];
            }
            break;   /* one line per slot and hash */
        }
    }
}

int BofPalPackActive(void) { return s_nlines > 0; }

void BofPalPackDraw(SnesBeamRasterObserver *observer, void *context)
{
    if (!s_nlines || !g_ppu || !PpuPixelsRequested() || !ppu_rasterReplayReady()) {
        snes_beam_frame_driver_draw_ppu_frame_observed(observer, context);
        return;
    }
    static uint16_t before[256];
    memcpy(before, g_ppu->cgram, sizeof before);
    memset(s_have, 0, sizeof s_have);
    /* beam_frame_driver.c snes_beam_frame_driver_draw_ppu_frame_observed, with the palette put in around each line. */
    ppu_rasterRenderBegin(g_ppu);
    for (int line = 1; line <= 224; line++) {
        ppu_rasterApplyLine(g_ppu, line - 1);
        apply_line(g_ppu, line);
        if (!g_snes->disableRender || observer) ppu_renderRasterLine(g_ppu, line);
        if (observer) observer(g_ppu, (unsigned)line, context);
        undo_line(g_ppu);
    }
    ppu_rasterRenderEnd(g_ppu);
    memcpy(g_ppu->cgram, before, sizeof before);   /* exactly as the game left it */
}

/* ---- the palette file for authors ---- */

static void write_palettes(void)
{
    if (!g_ppu) return;
    char path[1024], leaf[96];
    snprintf(leaf, sizeof leaf, "packs/palettes-%d.txt", snes_frame_counter);
    if (!snesrecomp_exe_dir_path("packs", path, sizeof path)) return;
#ifdef _WIN32
    CreateDirectoryA(path, NULL);
#else
    mkdir(path, 0755);
#endif
    if (!snesrecomp_exe_dir_path(leaf, path, sizeof path)) return;
    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, "[palpack] cannot write %s\n", path); return; }
    fprintf(f, "# Palettes on screen at frame %d (colour memory at the end of the frame).\n"
               "# Copy a line into a pack, remove the '#', and change the colours you want (docs/PALETTE_PACKS.md).\n",
            snes_frame_counter);
    for (int slot = 0; slot < 16; slot++) {
        const uint16_t *pal = &g_ppu->cgram[slot * 16];
        fprintf(f, "#slot %2d %08X ", slot, (unsigned)BofPalPackHash(pal));
        for (int c = 0; c < 16; c++) fprintf(f, " %04X", pal[c] & 0x7FFF);
        fprintf(f, "\n");
    }
    fclose(f);
    fprintf(stderr, "[palpack] wrote %s\n", path);
}

void BofPalPackAfterFrame(void)
{
    if (s_dump_at >= 0 && snes_frame_counter >= s_dump_at) { s_dump_at = -1; write_palettes(); }
}

/* ---- the option ---- */

static int pick_get(void *ud) { (void)ud; return s_pick; }
static void pick_set(void *ud, int v)
{
    (void)ud;
    if (v < 0 || v >= s_npacks) return;
    s_pick = v;
    load_pack(s_names[v]);
    char path[1024];
    if (!snesrecomp_exe_dir_path("palette_pack.txt", path, sizeof path)) return;
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "[palpack] cannot write %s\n", path); return; }
    fprintf(f, "%s\n", s_names[v]);
    fclose(f);
}
static void save_action(void *ud) { (void)ud; write_palettes(); }

void BofPalPackOnMachineReady(void)
{
    s_log = getenv("BOF_PALPACK_LOG") != NULL;
    const char *d = getenv("BOF_PALPACK_DUMP");
    if (d) s_dump_at = atol(d);
    scan_packs();
    char want[64] = "off", path[1024];
    if (snesrecomp_exe_dir_path("palette_pack.txt", path, sizeof path)) {
        FILE *f = fopen(path, "r");
        if (f) { if (!fgets(want, sizeof want, f)) want[0] = 0; fclose(f); }
        want[strcspn(want, "\r\n")] = 0;
    }
    const char *e = getenv("BOF_PALPACK");
    if (e && *e) snprintf(want, sizeof want, "%s", e);
    s_pick = 0;
    for (int i = 1; i < s_npacks; i++) if (!_stricmp(s_names[i], want)) s_pick = i;
    if (s_pick == 0 && strcmp(want, "off") && want[0]) fprintf(stderr, "[palpack] pack \"%s\" not in packs/; off\n", want);
    load_pack(s_names[s_pick]);
    for (int i = 0; i < s_npacks; i++) {
        size_t k = 0;
        for (; s_names[i][k] && k + 1 < sizeof s_choice_buf[i]; k++) {
            const char c = s_names[i][k];
            s_choice_buf[i][k] = c == '_' ? ' ' : (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
        }
        s_choice_buf[i][k] = 0;
        s_choice[i] = s_choice_buf[i];
    }
    SnesSettingItem it;
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Choice;
    it.label = "PALETTE PACK";
    it.choices = s_choice;
    it.count = s_npacks;
    it.get = pick_get;
    it.set = pick_set;
    it.help = "Recolours characters and enemies with a pack from the packs folder (made by people, see PALETTE_PACKS.md). "
              "The picture only: the game itself is never changed.";
    snes_settings_menu_add(&it);
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Action;
    it.label = "SAVE PALETTES";
    it.action = save_action;
    it.indent = 1;
    it.help = "Writes every palette now on screen, with its slot and hash, to packs/palettes-<frame>.txt, for making a pack.";
    snes_settings_menu_add(&it);
}
