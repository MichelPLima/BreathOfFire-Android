/* GBA battle UI (battle_ui.txt, gba_rom.txt; launcher rows Battles > GBA ROM and Battle UI; in-game BATTLE UI).
 *
 * Optional, off by default: the party's status panels from the Game Boy Advance release of Breath of Fire, drawn
 * by the HUD layer (snes_hud.h) over the battle screen's bottom strip. The art is read at start-up from the
 * player's OWN Breath of Fire (USA) GBA ROM, verified by size, header game code ABFE, SHA-256 and the battle
 * loader's literal pool, and kept in memory only (under 8 KB): nothing of either ROM is written to disk, and none
 * of it ships with the game. With no ROM, a wrong one or the option on SNES, nothing here draws and the game looks
 * exactly as before. Display only: nothing writes guest memory, so saves, replays, netplay, achievements and
 * Archipelago are untouched, and the SNES controls and menus are the game's own.
 *
 * GBA side (USA ROM offsets; asset locations worked out with Normmatt's GBA disassembly as a research reference):
 *   HUD parts  0x2D4CE4, 64 4bpp tiles, palette 0x2D4CC4: frame, "HP"/"AP" labels, gold digits, bar segments.
 *   portraits  0x240268, 16x32 each (2 tiles x 4 rows of 0x400 bytes, id*64 into a row), palettes 0x1505A8 + 32*id.
 *   One panel is 7x4 tiles (art 52x29): portrait at its left under a gold frame, "HP" + 3 digit cells over a
 *   32-pixel red bar (tiles 32 + lit pixels), "AP" + 3 digit cells over a green one (41 + lit pixels). Digits:
 *   tiles 5-13 are 1-9, 14 is 0, 15 blank; the AP set is the same at 21-31. A defeated member's portrait palette
 *   is halved, as on the GBA.
 *
 * SNES side. The battle's bottom strip is BG2 alone (BG1 is turned off mid-frame; the strip has no sprites or
 * BG3), built in $7E:2000 and copied to VRAM. Its windows share one set of frame tiles ($101 corners, $102
 * horizontal and $100 vertical edges). A party member's box is 7x8 tiles at column 2 + 7k: while commands are
 * chosen only box 0 shows, holding the member being commanded ($0F2B, 0-3); while actions play, one box per
 * front-row member. The actor and command windows open over the boxes' upper rows. The panels replace the boxes:
 *   - a box is found by its bottom frame row with ':' cells two and one rows above it (the H: and A: lines);
 *   - every other window is found by tracing its frame from a top-left corner, and stays in front: panel pixels in
 *     its cells are not drawn;
 *   - box cells outside those windows are painted black (the strip's own colour), and each box's panel is drawn
 *     1:1 two rows below the bottom of the windows above it (picture rows 193-221), at x = 16 + 56k, the same
 *     columns as the boxes; in widescreen over the centred 4:3 battle.
 * Numbers are the live ones from the member blocks ($1000 + n*$A0: +$4C/+$4E HP max/now, +$50/+$52 AP, +$0E
 * character id = GBA portrait id, +$49 bit 7 defeated), so they count down with the game's own HP drain. A value
 * over 999 drops the label and uses its cell as a fourth digit; over 9999, five digits at a 6-pixel pitch.
 * Forms with no GBA face (a dragon or a fusion keeps the member's block) use the member's own portrait. */
#include "bof_gbaui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#ifdef _MSC_VER
#pragma comment(lib, "comdlg32.lib")
#endif
#endif

#include "common_rtl.h"
#include "host_paths.h"
#include "sha256.h"
#include "snes_settings_menu.h"
#include "snes/ppu.h"

/* ---------------------------------------------------------------- the GBA ROM */

enum { kRomSize = 4194304 };
static const uint8_t kSha256[32] = {
    0x32, 0x89, 0xae, 0xc1, 0x93, 0x49, 0x7c, 0x86, 0xc3, 0xc7, 0x69, 0xb4, 0x2c, 0x10, 0x24, 0xa1,
    0xd4, 0x91, 0xd4, 0x8f, 0x15, 0xb9, 0x0f, 0xcb, 0x58, 0x91, 0x0d, 0xca, 0x0a, 0x79, 0x64, 0x7a,
};
enum {
    kHudTiles = 0x2D4CE4, kHudPal = 0x2D4CC4, kPortTiles = 0x240268, kPortPals = 0x1505A8,
    kPorts = 12, kPortRow = 0x400, kLiteralPool = 0x6B400,
};

typedef enum { kGbaNotSet, kGbaOk, kGbaMissing, kGbaWrong, kGbaUnreadable } GbaStatus;
static GbaStatus s_status = kGbaNotSet;
static char s_path[1024];

/* The art, decoded: 4bpp tiles as colour indices, and palettes as ARGB (index 0 transparent). */
static uint8_t s_hud[64][64];
static uint8_t s_port[kPorts][32][16];   /* id, row, column */
static uint32_t s_hud_rgb[16];
static uint32_t s_port_rgb[kPorts][16], s_port_dim[kPorts][16];

static uint32_t rgb555(uint16_t c)
{
    const unsigned r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return 0xFF000000u | ((r << 3 | r >> 2) << 16) | ((g << 3 | g >> 2) << 8) | (b << 3 | b >> 2);
}
static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t rd32le(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static FILE *open_utf8(const char *path)
{
#ifdef _WIN32
    wchar_t w[1024];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024) > 0) return _wfopen(w, L"rb");
    return NULL;
#else
    return fopen(path, "rb");
#endif
}

/* Checks the file and copies the art out of it. Nothing is kept but the decoded art. */
static GbaStatus load_rom(const char *path)
{
    if (!path || !path[0]) return kGbaNotSet;
    FILE *f = open_utf8(path);
    if (!f) return kGbaMissing;
    uint8_t *rom = (uint8_t *)malloc(kRomSize + 1);
    const size_t n = rom ? fread(rom, 1, kRomSize + 1, f) : 0;
    fclose(f);
    if (!rom) return kGbaUnreadable;
    GbaStatus st = kGbaOk;
    uint8_t digest[32];
    if (n != kRomSize || memcmp(rom + 0xAC, "ABFE", 4) != 0) st = kGbaWrong;
    else {
        sha256_compute(rom, kRomSize, digest);
        if (memcmp(digest, kSha256, 32) != 0) st = kGbaWrong;
        /* The battle loader's literal pool still names the HUD sets (a second guard on the offsets). */
        else if (rd32le(rom + kLiteralPool) != 0x082D4A04u || rd32le(rom + kLiteralPool + 8) != 0x082D5504u ||
                 rd32le(rom + kLiteralPool + 12) != 0x082D4CE4u) st = kGbaWrong;
    }
    if (st == kGbaOk) {
        for (int t = 0; t < 64; t++)
            for (int i = 0; i < 64; i++) {
                const uint8_t b = rom[kHudTiles + t * 32 + i / 2];
                s_hud[t][i] = (uint8_t)(i & 1 ? b >> 4 : b & 15);
            }
        for (int c = 0; c < 16; c++) s_hud_rgb[c] = rgb555(rd16le(rom + kHudPal + 2 * c) & 0x7FFF);
        for (int id = 0; id < kPorts; id++) {
            for (int row = 0; row < 4; row++)
                for (int col = 0; col < 2; col++)
                    for (int i = 0; i < 64; i++) {
                        const uint8_t b = rom[kPortTiles + row * kPortRow + id * 64 + col * 32 + i / 2];
                        s_port[id][row * 8 + i / 8][col * 8 + i % 8] = (uint8_t)(i & 1 ? b >> 4 : b & 15);
                    }
            for (int c = 0; c < 16; c++) {
                const uint16_t v = rd16le(rom + kPortPals + 32 * id + 2 * c) & 0x7FFF;
                s_port_rgb[id][c] = rgb555(v);
                s_port_dim[id][c] = rgb555((uint16_t)((v >> 1) & 0x3DEF));   /* the GBA's KO dimming */
            }
        }
    }
    memset(rom, 0, kRomSize);
    free(rom);
    return st;
}

/* ---------------------------------------------------------------- settings */

static int s_gba;   /* Battle UI: 0 SNES, 1 GBA (as chosen; draws only while the ROM is verified) */
static const char *const kUiWords[] = { "snes", "gba" };
static const char *const kUiTexts[] = { "SNES", "GBA" };

int BofGbaUiActive(void) { return s_gba && s_status == kGbaOk; }

static void write_word(const char *leaf, const char *text)
{
    char path[1024];
    if (!snesrecomp_exe_dir_path(leaf, path, sizeof path)) return;
    FILE *f = fopen(path, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

static void log_status(void)
{
    static const char *const kWhy[] = { "", "verified", "not found", "is not the Breath of Fire (USA) GBA ROM", "cannot be read" };
    if (s_status == kGbaNotSet) return;
    fprintf(stderr, "[gbaui] GBA ROM %s%s\n", kWhy[s_status], s_status == kGbaOk ? "" : "; battles keep the SNES look");
}

static int ui_get(void *ud) { (void)ud; return s_gba; }
static void ui_set(void *ud, int v)
{
    (void)ud;
    if (v < 0 || v > 1 || v == s_gba) return;
    if (v == 1 && s_status != kGbaOk) return;   /* GBA needs the verified ROM: the row stays on SNES */
    s_gba = v;
    char line[16];
    snprintf(line, sizeof line, "%s\n", kUiWords[v]);
    write_word("battle_ui.txt", line);
}
static int ui_dimmed(void *ud) { (void)ud; return s_status != kGbaOk; }

/* The GBA ROM row's label carries its status (the menu keeps the pointer, so the text can change). */
static char s_rom_label[48];
static void update_label(void)
{
    static const char *const kText[] = { "NOT SET", "VERIFIED", "NOT FOUND", "NOT THE USA ROM", "CANNOT READ" };
    snprintf(s_rom_label, sizeof s_rom_label, "GBA ROM: %s", kText[s_status]);
}

#ifdef _WIN32
static void choose_rom(void *ud)
{
    (void)ud;
    wchar_t file[1024] = L"";
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.lpstrFilter = L"GBA ROMs (*.gba)\0*.gba\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = 1024;
    ofn.lpstrTitle = L"Your Breath of Fire (USA) GBA ROM";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;
    char utf8[1024];
    if (WideCharToMultiByte(CP_UTF8, 0, file, -1, utf8, sizeof utf8, NULL, NULL) <= 0) return;
    const GbaStatus st = load_rom(utf8);
    if (st != kGbaOk) {
        /* Keep a ROM that was verified before; show why this one was refused. */
        if (s_status != kGbaOk) s_status = st;
        update_label();
        fprintf(stderr, "[gbaui] the chosen file was refused (%s)\n", st == kGbaWrong ? "not the USA GBA ROM" : "unreadable");
        return;
    }
    snprintf(s_path, sizeof s_path, "%s", utf8);
    s_status = kGbaOk;
    update_label();
    char line[1100];
    snprintf(line, sizeof line, "%s\n", utf8);
    write_word("gba_rom.txt", line);
    log_status();
}
#endif

static void read_first_line(const char *leaf, char *out, size_t cap)
{
    out[0] = 0;
    char path[1024];
    if (!snesrecomp_exe_dir_path(leaf, path, sizeof path)) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    if (!fgets(out, (int)cap, f)) out[0] = 0;
    fclose(f);
    char *p = out;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) memmove(p, p + 3, strlen(p + 3) + 1);
    size_t len = strlen(out);
    while (len && (out[len - 1] == '\n' || out[len - 1] == '\r' || out[len - 1] == ' ' || out[len - 1] == '"')) out[--len] = 0;
    while (out[0] == ' ' || out[0] == '"') memmove(out, out + 1, strlen(out));
}

/* ---------------------------------------------------------------- drawing */

static uint16_t map_entry(const Ppu *ppu, int layer, int col, int row)
{
    const unsigned base = PPU_bgTilemapAdr(ppu, layer);
    col &= 63; row &= 63;
    unsigned a = base + (unsigned)((row & 31) << 5) + (unsigned)(col & 31);
    if ((col & 32) && PPU_bgTilemapWider(ppu, layer)) a += 0x400;
    if ((row & 32) && PPU_bgTilemapHigher(ppu, layer)) a += PPU_bgTilemapWider(ppu, layer) ? 0x800 : 0x400;
    return ppu->vram[a & 0x7FFF];
}

enum { kCorner = 0x101, kEdgeH = 0x102, kEdgeV = 0x100, kTeeH = 0x103, kTeeV = 0x104, kColon = 0x0F9 };
enum { kPanelW = 52, kPanelH = 29 };

/* The strip's cells, in map rows/columns relative to the picture: row r covers picture rows 8r - 1 - vs ... */
static uint16_t s_map[32][32];
static uint8_t s_other[32][32];   /* cells of a window that is not a member box */
static int s_vs;                  /* BG2 vertical scroll: picture row y shows map line y + vs + 1 */

static int cell_row_of(int y) { return ((y + s_vs + 1) & 0xFF) >> 3; }
static int tile_at(int r, int c) { return (r < 0 || r > 31 || c < 0 || c > 31) ? 0 : s_map[r][c] & 0x3FF; }

/* A member box whose bottom frame row is r at column c (7 wide). */
static int is_box(int r, int c)
{
    if (tile_at(r, c) != kCorner || tile_at(r, c + 6) != kCorner) return 0;
    for (int k = 1; k < 6; k++) if (tile_at(r, c + k) != kEdgeH) return 0;
    return tile_at(r - 1, c + 2) == kColon && tile_at(r - 2, c + 2) == kColon && tile_at(r - 1, c) == kEdgeV;
}

/* Every window traced from a top-left corner is "another window" and stays in front, except a member box: a frame
 * as tall as the boxes on their bottom row (the boxes slide and widen into place, so a narrow or shifted one counts). */
static void mark_windows(int box_r)
{
    memset(s_other, 0, sizeof s_other);
    for (int r = 0; r < 31; r++)
        for (int c = 0; c < 31; c++) {
            if (tile_at(r, c) != kCorner) continue;
            const int right = tile_at(r, c + 1), down = tile_at(r + 1, c);
            if ((right != kEdgeH && right != kTeeH) || (down != kEdgeV && down != kTeeV)) continue;
            int c2 = c + 1;
            while (c2 < 32 && (tile_at(r, c2) == kEdgeH || tile_at(r, c2) == kTeeH)) c2++;
            if (tile_at(r, c2) != kCorner) continue;
            int r2 = r + 1;
            while (r2 < 32 && (tile_at(r2, c) == kEdgeV || tile_at(r2, c) == kTeeV)) r2++;
            if (tile_at(r2, c) != kCorner) continue;
            if (r2 == box_r && r == box_r - 7) continue;
            for (int y = r; y <= r2; y++)
                for (int x = c; x <= c2; x++) s_other[y][x] = 1;
        }
}

typedef struct Canvas { uint32_t *px; int stride, w, h, ox; unsigned bright; } Canvas;

static uint32_t lit(const Canvas *cv, uint32_t c)
{
    if (cv->bright >= 15) return c;
    const unsigned r = ((c >> 16) & 255) * cv->bright / 15, g = ((c >> 8) & 255) * cv->bright / 15, b = (c & 255) * cv->bright / 15;
    return 0xFF000000u | r << 16 | g << 8 | b;
}

/* One picture pixel (2x2 canvas pixels), unless a window in front owns that cell. */
static void plot(const Canvas *cv, int x, int y, uint32_t c)
{
    if (x < 0 || x > 255 || y < 0 || y > 223) return;
    const int col = x >> 3, row = cell_row_of(y);
    if (s_other[row][col]) return;
    const int cx = cv->ox + 2 * x, cy = 2 * y;
    if (cx < 0 || cx + 1 >= cv->w || cy + 1 >= cv->h) return;
    const uint32_t v = lit(cv, c);
    cv->px[cy * cv->stride + cx] = v; cv->px[cy * cv->stride + cx + 1] = v;
    cv->px[(cy + 1) * cv->stride + cx] = v; cv->px[(cy + 1) * cv->stride + cx + 1] = v;
}

/* HUD tile t at (x, y); mask 1: every opaque pixel, 2: only the digit ink (colours 1 and 3). */
static void put_tile(const Canvas *cv, int t, int x, int y, int hflip, int mask)
{
    for (int i = 0; i < 64; i++) {
        const uint8_t v = s_hud[t][i];
        if (!v || (mask == 2 && v != 1 && v != 3)) continue;
        const int tx = i & 7, ty = i >> 3;
        plot(cv, x + (hflip ? 7 - tx : tx), y + ty, s_hud_rgb[v]);
    }
}

/* The "HP" or "AP" label and the number, in the row's four cells (label + 3 digits). */
static void put_number(const Canvas *cv, int x, int y, int label, int one, int zero, int blank, unsigned value)
{
    char s[12];
    snprintf(s, sizeof s, "%u", value);
    const int n = (int)strlen(s);
    if (n <= 4) {
        if (n <= 3) put_tile(cv, label, x, y, 0, 1);
        for (int cell = n <= 3 ? 1 : 0; cell < 4; cell++) {
            const int k = cell - (4 - n);   /* index into s, right-aligned */
            put_tile(cv, k < 0 ? blank : s[k] == '0' ? zero : one + (s[k] - '1'), x + 8 * cell, y, 0, 1);
        }
        return;
    }
    /* Five digits or more (shown as at most 99999): blank cells, then the ink at a 6-pixel pitch. */
    if (n > 5) snprintf(s, sizeof s, "99999");
    for (int cell = 0; cell < 4; cell++) put_tile(cv, blank, x + 8 * cell, y, 0, 1);
    for (int k = 0; k < 5; k++) put_tile(cv, s[k] == '0' ? zero : one + (s[k] - '1'), x + 1 + 6 * k - 1, y, 0, 2);
}

static void put_bar(const Canvas *cv, int x, int y, int base, unsigned cur, unsigned max)
{
    unsigned fill = max ? (cur >= max ? 32 : cur * 32 / max) : 0;
    if (cur > 0 && fill == 0) fill = 1;
    for (int k = 0; k < 4; k++) {
        const int lit_px = (int)fill - 8 * k;
        put_tile(cv, base + (lit_px < 0 ? 0 : lit_px > 8 ? 8 : lit_px), x + 8 * k, y, 0, 1);
    }
}

static void draw_panel(const Canvas *cv, int x, int y, unsigned blk)
{
    const uint8_t *r = g_ram;
    int id = r[blk + 0x0E];
    if (id >= 8) id = 0;   /* no GBA face: never expected, the block keeps its member's id */
    const unsigned hp_max = r[blk + 0x4C] | r[blk + 0x4D] << 8, hp = r[blk + 0x4E] | r[blk + 0x4F] << 8;
    const unsigned ap_max = r[blk + 0x50] | r[blk + 0x51] << 8, ap = r[blk + 0x52] | r[blk + 0x53] << 8;
    const int ko = (r[blk + 0x49] & 0x80) || hp == 0;
    const uint32_t *pal = ko ? s_port_dim[id] : s_port_rgb[id];
    for (int py = 0; py < 32; py++)
        for (int px = 0; px < 16; px++)
            if (s_port[id][py][px]) plot(cv, x + px, y + py, pal[s_port[id][py][px]]);
    /* the frame (columns 0-1 over the portrait, column 6 the right edge) */
    static const int kLeft[4] = { 1, 17, 17, 16 }, kRight[4] = { 2, 18, 3, 19 };
    for (int row = 0; row < 4; row++) {
        put_tile(cv, kLeft[row], x, y + 8 * row, 0, 1);
        put_tile(cv, kLeft[row], x + 8, y + 8 * row, 1, 1);
        put_tile(cv, kRight[row], x + 48, y + 8 * row, 0, 1);
    }
    put_number(cv, x + 16, y, 4, 5, 14, 15, hp);
    put_bar(cv, x + 16, y + 8, 32, hp, hp_max);
    put_number(cv, x + 16, y + 16, 20, 21, 30, 31, ap);
    put_bar(cv, x + 16, y + 24, 41, ap, ap_max);
}

static int s_logged = -1;

int BofGbaUiDraw(uint32_t *px, int stride, int w, int h)
{
    const Ppu *ppu = g_ppu;
    if (!BofGbaUiActive() || !ppu || !(g_ram[0x0088] & 0x80) || PPU_forcedBlank(ppu) || !PPU_brightness(ppu)) return 0;
    if ((ppu->bgmode & 7) != 1 || (ppu->hScroll[1] & 0x3FF) != 0) return 0;
    s_vs = ppu->vScroll[1] & 0x3FF;
    if (s_vs & 0x300) s_vs -= 0x400;   /* a small negative scroll */
    /* The strip's rows only: picture rows 144-223. */
    memset(s_map, 0, sizeof s_map);
    for (int y = 144; y < 224; y++) {
        const int row = cell_row_of(y), line = (y + s_vs + 1) & 0x3FF;
        for (int c = 0; c < 32; c++) s_map[row][c] = map_entry(ppu, 1, c, line >> 3);
    }
    /* The member boxes, all on one bottom row (box 0 at column 2, or sliding in from 0-4). */
    int slots[4] = { 0 }, box_r = -1, c0 = 2, count = 0;
    static const int kStart[5] = { 2, 1, 3, 0, 4 };
    for (int r = 31; r >= 2 && box_r < 0; r--)
        for (int i = 0; i < 5 && box_r < 0; i++)
            if (is_box(r, kStart[i])) { box_r = r; c0 = kStart[i]; }
    if (box_r < 0) return 0;
    for (int k = 0; k < 4; k++) if (is_box(box_r, c0 + 7 * k)) { slots[k] = 1; count++; }
    if (!slots[0]) return 0;
    mark_windows(box_r);

    Canvas cv = { px, stride, w, h, 0, PPU_brightness(ppu) };
    const int fw = w / 2;
    cv.ox = fw > 256 ? 2 * ((fw - 256) / 2) : 0;

    /* Black over the boxes' rows wherever no other window is: the boxes, and their pieces while they slide in. */
    const int box_top = box_r - 7;
    for (int y = 144; y < 224; y++) {
        const int row = cell_row_of(y);
        if (row < box_top || row > box_r) continue;
        for (int x = 0; x < 256; x++) plot(&cv, x, y, 0xFF000000u);
    }
    /* The panels: under the lowest window row above the box's H line, two rows down. */
    const int y = 8 * (box_r - 2) - 1 - s_vs + 2;
    int members[4] = { -1, -1, -1, -1 };
    if (count == 1 && slots[0]) {
        /* Choosing commands: box 0 is the member being commanded. */
        int m = g_ram[0x0F2B];
        if (m > 3 || g_ram[0x1000 + m * 0xA0] == 0) m = 0;
        members[0] = m;
    } else {
        for (int k = 0; k < 4; k++) if (slots[k]) members[k] = k;
    }
    for (int k = 0; k < 4; k++) {
        if (members[k] < 0) continue;
        const unsigned blk = 0x1000u + (unsigned)members[k] * 0xA0u;
        if (!g_ram[blk]) continue;
        draw_panel(&cv, 16 + 56 * k, y, blk);
    }
    if (getenv("BOF_HUD_LOG") && s_logged != (count << 4 | members[0])) {
        s_logged = count << 4 | members[0];
        fprintf(stderr, "[gbaui] strip: %d box(es), bottom row %d, panels at y %d, first member %d\n", count, box_r, y, members[0]);
    }
    return 1;
}

/* ---------------------------------------------------------------- wiring */

void BofGbaUiOnMachineReady(void)
{
    char word[16];
    read_first_line("battle_ui.txt", word, sizeof word);
    const char *e = getenv("BOF_BATTLE_UI");   /* tests; never saved */
    if (e) snprintf(word, sizeof word, "%s", e);
    s_gba = !strcmp(word, "gba");
    read_first_line("gba_rom.txt", s_path, sizeof s_path);
    e = getenv("BOF_GBA_ROM");
    if (e) snprintf(s_path, sizeof s_path, "%s", e);
    s_status = load_rom(s_path);
    update_label();
    if (s_status != kGbaNotSet && (s_gba || s_status != kGbaOk)) log_status();

    SnesSettingItem it;
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Choice;
    it.label = "BATTLE UI";
    it.choices = kUiTexts;
    it.count = 2;
    it.get = ui_get;
    it.set = ui_set;
    it.dimmed = ui_dimmed;
    it.help = "GBA: the party's status panels from the Game Boy Advance version along the bottom of battles. Needs your "
              "own Breath of Fire (USA) GBA ROM (the GBA ROM row below, or the Companion); until then it stays SNES. "
              "Only the picture changes. Applies at once.";
    snes_settings_menu_add(&it);

#ifdef _WIN32
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Action;
    it.label = s_rom_label;
    it.action = choose_rom;
    it.indent = 1;
    it.help = "A: choose your own Breath of Fire (USA) Game Boy Advance ROM in a file picker. It is checked (size, game "
              "code ABFE, SHA-256) and read in memory only; nothing is copied or stored but its path.";
    snes_settings_menu_add(&it);
#endif
}
