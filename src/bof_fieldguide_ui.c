/* M14 Field Guide: the pause panel (snes_overlay_panel.h). Three pages:
 *   MAP       the room the hero is in (its island of chunks), drawn from the recorded walk attributes: floors,
 *             walls, one-way edges; exits from the game's door table (filled once used), chests open/closed from
 *             the game's own flags, "return later" notes, the hero. On the world map: the world around the hero.
 *   WORLD     the whole world map as explored, its entrances, the hero, and the game's own place list with the
 *             places visited ($87:CE94, flags $F0+).
 *   BESTIARY  every enemy the game can field, "not yet met" until met; numbers once defeated (or at once, with
 *             BESTIARY DETAILS = ALWAYS).
 * Text goes through fg_text() only, so the coming lowercase font is one change. Pad: L/R page, D-pad move,
 * Y zoom, B close. Keys: the Field Guide key or Escape closes. Mouse: click a page or an enemy, wheel scrolls,
 * drag pans the map.
 * Test hooks (never set in play): BOF_FG_OPEN_AT=<frame> opens the panel after that many main-loop passes; BOF_FG_PAGE=0..2 the
 * page it opens on. With SNESRECOMP_PANEL_SCRIPT / SNESRECOMP_PANEL_DUMP that gives headless dumps. */
#include "bof_fieldguide.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "snes_overlay_draw.h"
#include "snes_overlay_panel.h"
#include "bof_stats.h"

extern int snes_frame_counter;

enum { kW = 512, kH = 448, kMapX = 8, kMapY = 40, kMapW = 352, kMapH = 380, kSideX = 370 };
enum { kPageMap, kPageWorld, kPageBestiary, kPages };

static uint32_t s_px[kW * kH];
static int s_id = -1, s_open, s_request, s_page;
static int s_zoom;                       /* map pages: 0 fit, 1 close */
static int s_pan_x, s_pan_y;             /* cell offset from the hero (map pages) */
static int s_sel, s_scroll;              /* bestiary */
static uint32_t s_prev_pad, s_rep_ms;
static int s_drag, s_drag_x, s_drag_y;
static uint8_t s_mark[kFgChunks];

/* ---- colours: a dark field-guide plate, the game's own yellows for emphasis ---- */
#define C_BG      0xF20D1016u
#define C_PANEL   0xFF161B24u
#define C_LINE    0xFF2C3442u
#define C_TEXT    0xFFE8ECF2u
#define C_DIM     0xFF7D8796u
#define C_GOLD    0xFFFFD24Du
#define C_FLOOR   0xFF2E5A86u
#define C_WALL    0xFFC9D3E0u
#define C_EDGE    0xFFE8A93Cu
#define C_EXIT    0xFF5FD38Au
#define C_DOOR    0xFF5FC8FFu
#define C_HERO    0xFFFF5A4Eu
#define C_NOTE    0xFFFF9A3Cu

static void fg_text(int x, int y, const char *s, uint32_t col) { snes_ovl_draw_text(s_px, kW, kH, x, y, s, col, 1); }
static void fg_text2(int x, int y, const char *s, uint32_t col) { snes_ovl_draw_text(s_px, kW, kH, x, y, s, col, 2); }
static void rect(int x, int y, int w, int h, uint32_t c) { snes_ovl_fill_rect(s_px, kW, kH, x, y, w, h, c); }
static void frame(int x, int y, int w, int h, uint32_t c) { snes_ovl_stroke_rect(s_px, kW, kH, x, y, w, h, c); }
static void clip_rect(int x, int y, int w, int h, uint32_t c)
{
    if (x < kMapX) { w -= kMapX - x; x = kMapX; }
    if (y < kMapY) { h -= kMapY - y; y = kMapY; }
    if (x + w > kMapX + kMapW) w = kMapX + kMapW - x;
    if (y + h > kMapY + kMapH) h = kMapY + kMapH - y;
    if (w > 0 && h > 0) rect(x, y, w, h, c);
}

/* ---- world-map terrain: the world's codes get their own tints (one class can be sea or mountain) ---- */
static uint32_t world_colour(int attr)
{
    /* 0 open land, 9 sea (passes only in a travel mode), 3 and 4 land that blocks on foot, 2/6 one-way edges. */
    static const uint32_t k[16] = {
        0xFF4E8A3Eu, 0xFF6A5A46u, 0xFFE8A93Cu, 0xFF7A6248u, 0xFF2F5E2Au, 0xFF6A5A46u, 0xFFE8A93Cu, 0xFF5E9A4Au,
        0xFF5E9A4Au, 0xFF1F4E8Cu, 0xFF5E9A4Au, 0xFF5E9A4Au, 0xFFB8A46Au, 0xFF5E9A4Au, 0xFF5E9A4Au, 0xFF6A5A46u,
    };
    return k[attr & 15];
}

static uint32_t room_colour(int kind, int attr)
{
    switch (BofFgClass(kind, attr)) {
    case kFgCell_Floor: return C_FLOOR;
    case kFgCell_Wall: return C_WALL;
    case kFgCell_Edge: return C_EDGE;
    case kFgCell_Switch: return C_NOTE;
    default: return 0xFF404040u;
    }
}

/* ---- the shared map view: a rectangle of sheet cells drawn at `px` pixels a cell ---- */

typedef struct View { int world; int cx0, cy0, wc, hc; int px; int ox, oy; } View;   /* cells and the pixel origin */

static int cell_seen(int world, int gx, int gy, int *attr, int *kind, int *chest)
{
    if (world) { gx &= 511; gy &= 511; }
    else if (gx < 0 || gy < 0 || gx >= 512 || gy >= 4096) return 0;
    const int c = world ? ((gy >> 4) << 5) | (gx >> 4) : ((gy >> 4) << 5) | (gx >> 4);
    if (!world && !s_mark[c]) return 0;
    if (!BofFgCellSeen(c, gx & 15, gy & 15)) return 0;
    const FgChunk *k = BofFgChunk(c);
    *attr = BofFgCellAttr(c, gx & 15, gy & 15);
    *kind = k ? k->kind : 0;
    *chest = BofFgCellChest(c, gx & 15, gy & 15);
    return 1;
}

static void cell_to_px(const View *v, int gx, int gy, int *x, int *y)
{
    *x = v->ox + (gx - v->cx0) * v->px;
    *y = v->oy + (gy - v->cy0) * v->px;
}

static void draw_cells(const View *v)
{
    for (int j = 0; j < v->hc; j++)
        for (int i = 0; i < v->wc; i++) {
            int attr, kind, chest;
            const int gx = v->cx0 + i, gy = v->cy0 + j;
            if (!cell_seen(v->world, gx, gy, &attr, &kind, &chest)) continue;
            const uint32_t col = v->world ? world_colour(attr) : room_colour(kind, attr);
            clip_rect(v->ox + i * v->px, v->oy + j * v->px, v->px, v->px, col);
        }
}

/* The fit view of the world: every panel pixel samples one cell. */
static void draw_world_fit(int ox, int oy, int size)
{
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            int attr, kind, chest;
            if (cell_seen(1, x * 512 / size, y * 512 / size, &attr, &kind, &chest))
                s_px[(oy + y) * kW + ox + x] = world_colour(attr);
        }
}

static void marker(int x, int y, int size, uint32_t col, int filled)
{
    if (filled) clip_rect(x - size / 2, y - size / 2, size, size, col);
    else {
        clip_rect(x - size / 2, y - size / 2, size, 1, col); clip_rect(x - size / 2, y + size / 2, size, 1, col);
        clip_rect(x - size / 2, y - size / 2, 1, size, col); clip_rect(x + size / 2, y - size / 2, 1, size + 1, col);
    }
}

static void hero(int x, int y, int r)
{
    if (x < kMapX || y < kMapY || x >= kMapX + kMapW || y >= kMapY + kMapH) return;
    snes_ovl_fill_disc(s_px, kW, kH, x, y, r + 1, 0xFF000000u);
    snes_ovl_fill_disc(s_px, kW, kH, x, y, r, C_HERO);
}

/* ---- header, footer ---- */

static const char *const kPageNames[kPages] = { "MAP", "WORLD", "BESTIARY" };
static int s_tab_x[kPages], s_tab_w[kPages];

static void header(void)
{
    rect(0, 0, kW, 30, C_PANEL);
    rect(0, 30, kW, 1, C_LINE);
    fg_text(12, 11, "FIELD GUIDE", C_GOLD);
    int x = kW - 12;
    for (int p = kPages - 1; p >= 0; p--) {
        const int w = (int)strlen(kPageNames[p]) * 8 + 16;
        x -= w;
        s_tab_x[p] = x; s_tab_w[p] = w;
        if (p == s_page) rect(x, 5, w, 21, C_GOLD);
        else frame(x, 5, w, 21, C_LINE);
        fg_text(x + 8, 11, kPageNames[p], p == s_page ? 0xFF101010u : C_DIM);
        x -= 6;
    }
}

static void footer(const char *rest)
{
    rect(0, kH - 22, kW, 22, C_PANEL);
    rect(0, kH - 23, kW, 1, C_LINE);
    int x = 10;
    snes_ovl_draw_button(s_px, kW, kH, x, kH - 20, 'L', C_DIM); x += 20;
    snes_ovl_draw_button(s_px, kW, kH, x, kH - 20, 'R', C_DIM); x += 22;
    fg_text(x, kH - 15, "PAGE", C_DIM); x += 48;
    snes_ovl_draw_button(s_px, kW, kH, x, kH - 20, 'B', SNES_OVL_COL_B); x += 22;
    fg_text(x, kH - 15, "CLOSE", C_DIM); x += 56;
    fg_text(x, kH - 15, rest, C_DIM);
}

static void side_title(int y, const char *s) { fg_text(kSideX, y, s, C_GOLD); rect(kSideX, y + 10, kW - kSideX - 8, 1, C_LINE); }
static void side_row(int y, const char *label, const char *value)
{
    fg_text(kSideX, y, label, C_DIM);
    fg_text(kW - 8 - (int)strlen(value) * 8, y, value, C_TEXT);
}
static void swatch(int y, uint32_t col, const char *label, int box)
{
    if (box) marker(kSideX + 4, y + 3, 7, col, 0);
    else rect(kSideX, y, 8, 8, col);
    fg_text(kSideX + 14, y, label, C_TEXT);
}

/* ---- MAP page ---- */

static const char *kind_word(int kind)
{
    switch (kind) { case 0: return "WORLD MAP"; case 1: return "TOWN"; case 2: return "INDOORS"; case 3: return "DUNGEON"; default: return "SPECIAL"; }
}

static void draw_doors_room(const View *v, int *exits, int *used)
{
    /* The maps recorded on the island's chunks. */
    int maps[32], nm = 0;
    for (int c = 0; c < kFgChunks; c++) {
        if (!s_mark[c]) continue;
        const FgChunk *k = BofFgChunk(c);
        if (!k) continue;
        int dup = 0;
        for (int i = 0; i < nm; i++) if (maps[i] == k->map) dup = 1;
        if (!dup && nm < 32) maps[nm++] = k->map;
    }
    FgDoor doors[256];
    for (int m = 0; m < nm; m++) {
        const int n = BofFgDoors(maps[m], doors, 256);
        for (int i = 0; i < n; i++) {
            const int gx = doors[i].sx >> 4, gy = doors[i].sy >> 4;
            int attr, kind, chest;
            if (!cell_seen(0, gx, gy, &attr, &kind, &chest)) continue;
            const int u = BofFgDoorUsed(doors[i].offset) || BofFgMapEntered(doors[i].dst_map);
            (*exits)++; if (u) (*used)++;
            int x, y;
            cell_to_px(v, gx, gy, &x, &y);
            marker(x + v->px / 2, y + v->px / 2, v->px < 5 ? 5 : v->px, doors[i].dst_map == 0 ? C_EXIT : C_DOOR, u);
        }
    }
}

static void draw_map_page(void)
{
    unsigned hx = 0, hy = 0;
    int map = 0, kind = 0;
    if (!BofFgHere(&map, &kind, &hx, &hy)) {
        fg_text(kMapX + 16, kMapY + 16, "NOTHING EXPLORED YET", C_DIM);
        footer("");
        return;
    }
    const int world = map == 0;
    char buf[64];
    rect(kMapX - 1, kMapY - 1, kMapW + 2, kMapH + 2, C_LINE);
    rect(kMapX, kMapY, kMapW, kMapH, 0xFF05070Au);
    View v;
    memset(&v, 0, sizeof v);
    v.world = world;
    const int hgx = (int)((world ? hx & 0x1FFF : hx) >> 4), hgy = (int)((world ? hy & 0x1FFF : hy) >> 4);
    int island = 0;
    if (world) {
        v.px = s_zoom ? 6 : 3;
    } else {
        island = BofFgIslandOf(BofFgChunkIndex(hx, hy, 0), s_mark);
        int r0 = 256, r1 = -1, c0 = 32, c1 = -1;
        for (int c = 0; c < kFgChunks; c++) if (s_mark[c]) {
            const int r = c >> 5, col = c & 31;
            if (r < r0) r0 = r; if (r > r1) r1 = r; if (col < c0) c0 = col; if (col > c1) c1 = col;
        }
        if (island) {
            /* Fit the explored part of the island, not its whole bounding box. */
            int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
            for (int gy = r0 * 16; gy < (r1 + 1) * 16; gy++)
                for (int gx = c0 * 16; gx < (c1 + 1) * 16; gx++) {
                    int a, k2, ch;
                    if (!cell_seen(0, gx, gy, &a, &k2, &ch)) continue;
                    if (gx < x0) x0 = gx; if (gx > x1) x1 = gx; if (gy < y0) y0 = gy; if (gy > y1) y1 = gy;
                }
            if (x1 < 0) { x0 = x1 = hgx; y0 = y1 = hgy; }
            const int wc = x1 - x0 + 3, hc = y1 - y0 + 3;
            int px = kMapW / wc < kMapH / hc ? kMapW / wc : kMapH / hc;
            if (px > 12) px = 12;
            if (px < 3) px = 3;
            if (s_zoom) px = px * 2 > 12 ? 12 : px * 2;
            v.px = px;
            if (wc * px <= kMapW && hc * px <= kMapH && !s_zoom) {
                v.wc = wc; v.hc = hc; v.cx0 = x0 - 1; v.cy0 = y0 - 1;
                v.ox = kMapX + (kMapW - wc * px) / 2; v.oy = kMapY + (kMapH - hc * px) / 2;
            }
        } else v.px = 6;
    }
    if (!v.wc) {   /* centred on the hero, panned */
        v.wc = kMapW / v.px + 1; v.hc = kMapH / v.px + 1;
        v.cx0 = hgx + s_pan_x - v.wc / 2; v.cy0 = hgy + s_pan_y - v.hc / 2;
        v.ox = kMapX; v.oy = kMapY;
    }
    draw_cells(&v);
    int exits = 0, used = 0, chests = 0, opened = 0;
    if (!world) {
        draw_doors_room(&v, &exits, &used);
        for (int j = 0; j < v.hc; j++)
            for (int i = 0; i < v.wc; i++) {
                int attr, k2, ch;
                const int gx = v.cx0 + i, gy = v.cy0 + j;
                if (!cell_seen(0, gx, gy, &attr, &k2, &ch) || !ch) continue;
                const FgChunk *k = BofFgChunk(((gy >> 4) << 5) | (gx >> 4));
                const int st = BofFgChestState(k ? k->map : map, (unsigned)gx << 4, (unsigned)gy << 4);
                chests++; if (st == 1) opened++;
                int x, y;
                cell_to_px(&v, gx, gy, &x, &y);
                const int s = v.px > 4 ? v.px - 2 : v.px;
                clip_rect(x + (v.px - s) / 2, y + (v.px - s) / 2, s, s, st == 1 ? 0xFF6A6050u : C_GOLD);
            }
    } else {
        FgDoor doors[128];
        const int n = BofFgDoors(0, doors, 128);
        for (int i = 0; i < n; i++) {
            const int gx = doors[i].sx >> 4, gy = doors[i].sy >> 4;
            int attr, k2, ch;
            if (!cell_seen(1, gx, gy, &attr, &k2, &ch)) continue;
            exits++;
            const int u = BofFgMapEntered(doors[i].dst_map) || BofFgDoorUsed(doors[i].offset);
            if (u) used++;
            int dx = ((gx - v.cx0) & 511), dy = ((gy - v.cy0) & 511);
            if (dx >= v.wc || dy >= v.hc) continue;
            marker(v.ox + dx * v.px + v.px / 2, v.oy + dy * v.px + v.px / 2, v.px + 2, C_EXIT, u);
        }
    }
    /* Notes on this room. */
    int notes = 0, solved = 0;
    for (int i = 0; i < BofFgNoteCount(); i++) {
        const FgNote *n = BofFgNote(i);
        const int on = world ? n->map == 0 : s_mark[BofFgChunkIndex(n->x, n->y, 0)] != 0;
        if (!on) continue;
        notes++;
        const int ok = BofFgNoteSolved(n);
        if (ok) solved++;
        int x, y;
        cell_to_px(&v, n->x >> 4, n->y >> 4, &x, &y);
        if (x >= kMapX && y >= kMapY && x < kMapX + kMapW - 8 && y < kMapY + kMapH - 8)
            fg_text(x + v.px / 2 - 4, y + v.px / 2 - 4, ok ? "+" : "!", ok ? C_EXIT : C_NOTE);
    }
    int x, y;
    cell_to_px(&v, hgx, hgy, &x, &y);
    hero(x + v.px / 2, y + v.px / 2, v.px < 6 ? 3 : v.px / 2);

    /* Side column. */
    side_title(42, world ? "WORLD MAP" : "THIS AREA");
    int sy = 58;
    if (!world) {
        fg_text(kSideX, sy, kind_word(kind), C_TEXT); sy += 12;
        snprintf(buf, sizeof buf, "MAP %03X", map); fg_text(kSideX, sy, buf, C_DIM); sy += 18;
    } else sy += 8;
    snprintf(buf, sizeof buf, "%d/%d", used, exits); side_row(sy, world ? "ENTRANCES" : "EXITS USED", buf); sy += 12;
    if (!world) { snprintf(buf, sizeof buf, "%d/%d", opened, chests); side_row(sy, "CHESTS OPEN", buf); sy += 12; }
    snprintf(buf, sizeof buf, "%d/%d", solved, notes); side_row(sy, "BLOCKED", buf); sy += 22;
    side_title(sy, "KEY"); sy += 16;
    if (world) {
        swatch(sy, 0xFF4E8A3Eu, "LAND", 0); sy += 12;
        swatch(sy, 0xFF1F4E8Cu, "SEA", 0); sy += 12;
        swatch(sy, 0xFF7A6248u, "HILLS", 0); sy += 12;
        swatch(sy, 0xFF2F5E2Au, "WOODS", 0); sy += 12;
        swatch(sy, C_EXIT, "ENTRANCE", 1); sy += 12;
    } else {
        swatch(sy, C_FLOOR, "FLOOR", 0); sy += 12;
        swatch(sy, C_WALL, "WALL", 0); sy += 12;
        swatch(sy, C_EDGE, "LEDGE/STAIR", 0); sy += 12;
        swatch(sy, C_DOOR, "DOOR", 1); sy += 12;
        swatch(sy, C_EXIT, "WAY OUT", 1); sy += 12;
        swatch(sy, C_GOLD, "CHEST", 0); sy += 12;
        swatch(sy, 0xFF6A6050u, "OPENED", 0); sy += 12;
    }
    fg_text(kSideX, sy, "!", C_NOTE); fg_text(kSideX + 14, sy, "RETURN LATER", C_TEXT); sy += 12;
    fg_text(kSideX, sy, "+", C_EXIT); fg_text(kSideX + 14, sy, "CLEARED", C_TEXT); sy += 12;
    snes_ovl_fill_disc(s_px, kW, kH, kSideX + 4, sy + 4, 4, C_HERO); fg_text(kSideX + 14, sy, "YOU", C_TEXT); sy += 16;
    fg_text(kSideX, sy, "FILLED: VISITED", C_DIM);
    footer("DPAD MOVE  Y ZOOM");
}

/* ---- WORLD page ---- */

static void draw_world_page(void)
{
    rect(kMapX - 1, kMapY - 1, kMapW + 2, kMapW + 2, C_LINE);
    rect(kMapX, kMapY, kMapW, kMapW, 0xFF05070Au);
    int map = -1, kind = 0;
    unsigned hx = 0, hy = 0;
    BofFgHere(&map, &kind, &hx, &hy);
    (void)kind;
    hx &= 0x1FFF; hy &= 0x1FFF;
    View v;
    memset(&v, 0, sizeof v);
    v.world = 1;
    if (!s_zoom) {
        draw_world_fit(kMapX, kMapY, kMapW);
    } else {
        v.px = 2; v.wc = kMapW / 2; v.hc = kMapW / 2;
        v.cx0 = (int)(hx >> 4) + s_pan_x - v.wc / 2; v.cy0 = (int)(hy >> 4) + s_pan_y - v.hc / 2;
        v.ox = kMapX; v.oy = kMapY;
        draw_cells(&v);
    }
    FgDoor doors[128];
    const int n = BofFgDoors(0, doors, 128);
    int found = 0, visited = 0;
    for (int i = 0; i < n; i++) {
        const int gx = doors[i].sx >> 4, gy = doors[i].sy >> 4;
        int attr, k2, ch;
        if (!cell_seen(1, gx, gy, &attr, &k2, &ch)) continue;
        found++;
        const int u = BofFgMapEntered(doors[i].dst_map) || BofFgDoorUsed(doors[i].offset);
        if (u) visited++;
        int x, y;
        if (!s_zoom) { x = kMapX + gx * kMapW / 512; y = kMapY + gy * kMapW / 512; }
        else { x = v.ox + ((gx - v.cx0) & 511) * 2; y = v.oy + ((gy - v.cy0) & 511) * 2; }
        marker(x, y, 5, C_EXIT, u);
    }
    if (map == 0) {
        int x, y;
        if (!s_zoom) { x = kMapX + (int)(hx >> 4) * kMapW / 512; y = kMapY + (int)(hy >> 4) * kMapW / 512; }
        else { x = v.ox + v.wc; y = v.oy + v.hc; x = v.ox + ((int)(hx >> 4) - v.cx0) * 2; y = v.oy + ((int)(hy >> 4) - v.cy0) * 2; }
        hero(x, y, 3);
    }
    char buf[64];
    side_title(42, "PLACES");
    int sy = 58, nv = 0;
    for (int i = 0; i < BofFgPlaceCount(); i++) {
        char name[16];
        const int vis = BofFgPlaceVisited(i);
        if (vis) { nv++; BofFgPlaceName(i, name, sizeof name); fg_text(kSideX, sy, name, C_TEXT); }
        else fg_text(kSideX, sy, "- - -", C_LINE);
        sy += 11;
    }
    sy += 6;
    snprintf(buf, sizeof buf, "%d/%d", nv, BofFgPlaceCount()); side_row(sy, "VISITED", buf); sy += 12;
    snprintf(buf, sizeof buf, "%d/%d", visited, found); side_row(sy, "ENTRANCES", buf); sy += 18;
    fg_text(kSideX, sy, "THE GAME'S OWN", C_DIM); sy += 10;
    fg_text(kSideX, sy, "WARP LIST", C_DIM);
    rect(kMapX, kMapY + kMapW + 6, kMapW, 1, C_LINE);
    fg_text(kMapX, kMapY + kMapW + 12, s_zoom ? "CLOSE VIEW AROUND YOU" : "THE WHOLE WORLD, AS EXPLORED", C_DIM);
    footer("Y ZOOM  DPAD MOVE");
}

/* ---- BESTIARY page ---- */

static int s_list[kFgEnemies], s_nlist;

static void build_list(void)
{
    s_nlist = 0;
    for (int id = 0; id < kFgEnemies; id++) if (BofFgEnemy(id)->used || BofFgEnemySeen(id)) s_list[s_nlist++] = id;
    if (s_sel >= s_nlist) s_sel = s_nlist - 1;
    if (s_sel < 0) s_sel = 0;
}

enum { kRows = 30, kRowH = 12, kListY = 58 };

static void draw_bestiary_page(void)
{
    build_list();
    char buf[96];
    int seen = 0, beaten = 0;
    for (int i = 0; i < s_nlist; i++) { seen += BofFgEnemySeen(s_list[i]); beaten += BofFgEnemyDefeated(s_list[i]); }
    snprintf(buf, sizeof buf, "MET %d/%d", seen, s_nlist); fg_text(12, 42, buf, C_TEXT);
    snprintf(buf, sizeof buf, "DEFEATED %d", beaten); fg_text(112, 42, buf, C_TEXT);
    rect(8, 54, 196, 1, C_LINE);
    if (s_sel < s_scroll) s_scroll = s_sel;
    if (s_sel >= s_scroll + kRows) s_scroll = s_sel - kRows + 1;
    for (int r = 0; r < kRows && s_scroll + r < s_nlist; r++) {
        const int i = s_scroll + r, id = s_list[i], y = kListY + r * kRowH;
        const int met = BofFgEnemySeen(id);
        if (i == s_sel) rect(8, y - 2, 196, kRowH, 0xFF2A3546u);
        snprintf(buf, sizeof buf, "%03d", i + 1);
        fg_text(12, y, buf, C_DIM);
        fg_text(46, y, met ? BofFgEnemy(id)->name : "? ? ? ? ?", met ? C_TEXT : (i == s_sel ? C_DIM : C_LINE));
        if (BofFgEnemyDefeated(id)) fg_text(188, y, "+", C_EXIT);
    }
    if (s_nlist > kRows) {   /* scroll bar */
        const int h = kRows * kRowH, bh = h * kRows / s_nlist, by = kListY - 2 + (h - bh) * s_scroll / (s_nlist - kRows);
        rect(206, kListY - 2, 2, h, C_LINE); rect(206, by, 2, bh, C_DIM);
    }
    /* Detail. */
    const int dx = 220;
    rect(dx - 6, 40, 1, kH - 70, C_LINE);
    if (!s_nlist) { footer(""); return; }
    const int id = s_list[s_sel];
    const FgEnemy *e = BofFgEnemy(id);
    const int met = BofFgEnemySeen(id), won = BofFgEnemyDefeated(id);
    snprintf(buf, sizeof buf, "NO. %03d", s_sel + 1);
    fg_text(dx, 44, buf, C_DIM);
    if (!met) {
        fg_text2(dx, 62, "NOT YET MET", C_LINE);
        fg_text(dx, 96, "THIS ENEMY HAS NOT CROSSED", C_DIM);
        fg_text(dx, 108, "YOUR PATH YET.", C_DIM);
        footer("UP/DOWN CHOOSE");
        return;
    }
    fg_text2(dx, 62, e->name, C_GOLD);
    int y = 92;
    const uint32_t kills = BofStatsEnemyKills(kBofScope_Save, id);
    if (won) snprintf(buf, sizeof buf, kills ? "DEFEATED %u TIME%s" : "DEFEATED", kills, kills == 1 ? "" : "S");
    else snprintf(buf, sizeof buf, "MET, NOT YET DEFEATED");
    fg_text(dx, y, buf, won ? C_EXIT : C_NOTE); y += 20;
    if (!won && !BofFgDetailsAlways()) {
        fg_text(dx, y, "DEFEAT IT TO LEARN ITS", C_DIM); y += 12;
        fg_text(dx, y, "STRENGTH, REWARDS AND DROPS.", C_DIM);
    } else {
        #define ROW(label, ...) do { fg_text(dx, y, label, C_DIM); snprintf(buf, sizeof buf, __VA_ARGS__); fg_text(dx + 96, y, buf, C_TEXT); y += 13; } while (0)
        ROW("LEVEL", "%u", e->level);
        ROW("HP", "%u", e->hp);
        ROW("AP", "%u", e->ap);
        ROW("EXP", "%u", e->exp);
        ROW("GOLD", "%u", e->gold);
        y += 8;
        char a[16], b[16];
        BofFgItemName(e->drop_common, a, sizeof a);
        BofFgItemName(e->drop_rare, b, sizeof b);
        const double p = e->drop_chance256 / 256.0 * 100.0;
        ROW("DROPS", "%s %.1f%%", a, p * 14.0 / 16.0);
        ROW("RARE", "%s %.1f%%", b, p * 2.0 / 16.0);
        fg_text(dx, y, "ONLY THE LAST ENEMY OF A BATTLE", C_DIM); y += 10;
        fg_text(dx, y, "ROLLS FOR A DROP.", C_DIM); y += 18;
        #undef ROW
    }
    y = y < 300 ? 300 : y;
    fg_text(dx, y, "FOUND", C_GOLD); rect(dx, y + 10, kW - dx - 8, 1, C_LINE); y += 16;
    if (e->world) { fg_text(dx, y, "ON THE WORLD MAP", C_TEXT); y += 12; }
    if (e->story) { fg_text(dx, y, "IN A STORY BATTLE", C_TEXT); y += 12; }
    if (e->nmaps) {
        int known = 0;
        char line[80] = "";
        for (int i = 0; i < e->nmaps; i++) {
            if (!BofFgMapEntered(e->maps[i])) continue;
            known++;
            if (strlen(line) < 30) { char t[8]; snprintf(t, sizeof t, "%s%03X", line[0] ? " " : "", e->maps[i]); strcat(line, t); }
        }
        snprintf(buf, sizeof buf, "IN %d AREA%s (%d VISITED)", e->nmaps, e->nmaps == 1 ? "" : "S", known);
        fg_text(dx, y, buf, C_TEXT); y += 12;
        if (known) { snprintf(buf, sizeof buf, "MAPS %s", line); fg_text(dx, y, buf, C_DIM); }
    }
    footer("UP/DOWN CHOOSE  LEFT/RIGHT PAGE");
}

/* ---- panel callbacks ---- */

static int ui_image(const uint32_t **px, int *w, int *h)
{
    for (int i = 0; i < kW * kH; i++) s_px[i] = C_BG;
    header();
    if (getenv("BOF_FG_LOG") && atoi(getenv("BOF_FG_LOG")) > 1) {
        int n = 0, ch = 0;
        for (int c = 0; c < kFgChunks; c++) if (BofFgChunk(c)) { ch++; for (int i = 0; i < 256; i++) n += BofFgCellSeen(c, i & 15, i >> 4); }
        int first = -1; for (int c = 0; c < kFgChunks && first < 0; c++) if (BofFgChunk(c)) first = c;
        int hm, hk; unsigned hx, hy;
        if (BofFgHere(&hm, &hk, &hx, &hy)) {
            for (int dy = -3; dy <= 3; dy++) {
                fprintf(stderr, "[fg] near hero:");
                for (int dx = -3; dx <= 3; dx++) {
                    const int gx = (int)(hx >> 4) + dx, gy = (int)(hy >> 4) + dy, c = ((gy >> 4) << 5) | (gx >> 4);
                    if (BofFgCellSeen(c, gx & 15, gy & 15)) fprintf(stderr, " %2d", BofFgCellAttr(c, gx & 15, gy & 15)); else fprintf(stderr, "  .");
                }
                fprintf(stderr, "\n");
            }
        }
        fprintf(stderr, "[fg] panel: %d chunks, %d cells seen, first %d, hero %d,%d map %d page %d\n", ch, n, first, g_ram[0x1006] | g_ram[0x1007] << 8, g_ram[0x1009] | g_ram[0x100A] << 8, g_ram[0xC8E], s_page);
    }
    if (s_page == kPageMap) draw_map_page();
    else if (s_page == kPageWorld) draw_world_page();
    else draw_bestiary_page();
    *px = s_px; *w = kW; *h = kH;
    return 1;
}

static int ui_requested(void)
{
    static int open_at = -2, iterations;
    if (open_at == -2) open_at = getenv("BOF_FG_OPEN_AT") ? atoi(getenv("BOF_FG_OPEN_AT")) : -1;
    if (open_at >= 0 && ++iterations >= open_at && BofStatsInGame()) { open_at = -1; s_request = 1; }
    if (!s_request) return 0;
    s_request = 0;
    s_open = 1;
    static int first = 1;
    if (first && getenv("BOF_FG_PAGE")) s_page = atoi(getenv("BOF_FG_PAGE")) % kPages;
    first = 0;
    s_pan_x = s_pan_y = 0;
    build_list();   /* the bestiary opens on the last enemy met, not on a row of question marks */
    if (s_nlist && !BofFgEnemySeen(s_list[s_sel]))
        for (int i = 0; i < s_nlist; i++) if (BofFgEnemySeen(s_list[i])) s_sel = i;
    if (s_sel < s_scroll || s_sel >= s_scroll + kRows) s_scroll = s_sel - kRows / 2 < 0 ? 0 : s_sel - kRows / 2;
    s_prev_pad = ~0u;   /* buttons held as it opens do nothing */
    return 1;
}
static int ui_is_open(void) { return s_open; }
static void ui_close(void) { s_open = 0; s_drag = 0; }

static void page(int d) { s_page = (s_page + kPages + d) % kPages; s_pan_x = s_pan_y = 0; s_zoom = 0; }

static void move(int dx, int dy)
{
    if (s_page == kPageBestiary) {
        if (dy) { s_sel += dy; if (s_sel < 0) s_sel = 0; if (s_sel >= s_nlist) s_sel = s_nlist - 1; }
        if (dx) { s_sel += dx * kRows; if (s_sel < 0) s_sel = 0; if (s_sel >= s_nlist) s_sel = s_nlist - 1; }
        return;
    }
    const int step = s_page == kPageWorld ? 16 : 4;
    s_pan_x += dx * step; s_pan_y += dy * step;
}

static void ui_nav(uint32_t pad, uint32_t ms)
{
    if (s_prev_pad == ~0u) { s_prev_pad = pad; s_rep_ms = ms; return; }
    const uint32_t pressed = pad & ~s_prev_pad;
    const uint32_t dirs = SNES_PAD_UP | SNES_PAD_DOWN | SNES_PAD_LEFT | SNES_PAD_RIGHT;
    uint32_t act = pressed;
    if (pad & dirs) {
        if (pressed & dirs) s_rep_ms = ms + SNES_OVL_REPEAT_DELAY;
        else if (ms >= s_rep_ms) { act |= pad & dirs; s_rep_ms = ms + SNES_OVL_REPEAT_RATE; }
    }
    s_prev_pad = pad;
    if (act & SNES_PAD_B) { s_open = 0; return; }
    if (act & SNES_PAD_L) page(-1);
    if (act & SNES_PAD_R) page(1);
    if (act & SNES_PAD_Y) { s_zoom = !s_zoom; s_pan_x = s_pan_y = 0; }
    if (act & SNES_PAD_UP) move(0, -1);
    if (act & SNES_PAD_DOWN) move(0, 1);
    if (act & SNES_PAD_LEFT) move(-1, 0);
    if (act & SNES_PAD_RIGHT) move(1, 0);
}

static void ui_key(int key, int repeat)
{
    (void)repeat;
    if (key == 27 || key == 8 || key == 'm' || key == 'n' || key == 'g' || key == 'j' || key == 'k') s_open = 0;
    else if (key == '\t') page(1);
}

static void ui_mouse(const SnesOverlayMouse *m)
{
    if (!m->inside) { s_drag = 0; return; }
    if (m->event == kSnesOverlayMouse_Down && m->button == 1) {
        if (m->y < 30) {
            for (int p = 0; p < kPages; p++)
                if (m->x >= s_tab_x[p] && m->x < s_tab_x[p] + s_tab_w[p]) { if (p != s_page) page(p - s_page); return; }
            return;
        }
        if (s_page == kPageBestiary && m->x < 210 && m->y >= kListY - 2) {
            const int r = (m->y - kListY + 2) / kRowH;
            if (r >= 0 && r < kRows && s_scroll + r < s_nlist) s_sel = s_scroll + r;
            return;
        }
        if (s_page != kPageBestiary && m->x >= kMapX && m->x < kMapX + kMapW && m->y >= kMapY && m->y < kMapY + kMapH) {
            if (m->clicks >= 2) { s_zoom = !s_zoom; s_pan_x = s_pan_y = 0; return; }
            s_drag = 1; s_drag_x = m->x; s_drag_y = m->y;
        }
    } else if (m->event == kSnesOverlayMouse_Up) {
        s_drag = 0;
    } else if (m->event == kSnesOverlayMouse_Move && s_drag && (m->buttons & 1)) {
        const int cell = s_page == kPageWorld ? 2 : 6;
        const int dx = (s_drag_x - m->x) / cell, dy = (s_drag_y - m->y) / cell;
        if (dx || dy) { s_pan_x += dx; s_pan_y += dy; s_drag_x -= dx * cell; s_drag_y -= dy * cell; }
    } else if (m->event == kSnesOverlayMouse_Wheel) {
        if (s_page == kPageBestiary) move(0, -m->wheel_y * 3);
        else if (m->wheel_y > 0) s_zoom = 1;
        else if (m->wheel_y < 0) s_zoom = 0;
    }
}

void BofFgUiRequestOpen(void) { s_request = 1; }

void BofFgUiRegister(void)
{
    SnesOverlayPanel p;
    memset(&p, 0, sizeof p);
    p.name = "field guide";
    p.open_requested = ui_requested;
    p.is_open = ui_is_open;
    p.close = ui_close;
    p.poll_nav = ui_nav;
    p.handle_key = ui_key;
    p.handle_mouse = ui_mouse;
    p.image = ui_image;
    s_id = snes_overlay_panel_register(&p);
    if (s_id < 0) fprintf(stderr, "[fg] the Field Guide panel could not be registered\n");
}
