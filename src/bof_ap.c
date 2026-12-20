/* Archipelago multiworld client, game side. The network side (protocol, socket, worker thread) is
 * src/bof_ap_net.c; docs/ARCHIPELAGO.md is the player's and tester's description.
 *
 * Settings: archipelago.ini [Archipelago] in the data folder, written by the Companion launcher:
 *   Enabled on/off, Host, Port, Slot, PasswordProtected (DPAPI, current user, base64) or Password (plain, tests).
 *   Test overrides: BOF_AP=on, BOF_AP_HOST, BOF_AP_PORT, BOF_AP_SLOT, BOF_AP_PASSWORD.
 *
 * Locations (ids 0xB0F0000 + kind << 12 + key; the APWorld uses the same numbers): every chest, trapped chest
 * and drawer/pot (kind 0, key = chest flag), hidden spot (kind 1, key = hidden flag) and the four fishing spots
 * that hold Dragon gear (kind 2, key = event flag), as read from the player's ROM by the randomizer's own
 * locator (src/bof_rando_gen.c), minus key items and anything but quantity one: the same set the randomizer
 * shuffles. A location is checked when the game sets its flag ($7E:5400 chests, $54D0 hidden, $5480 events);
 * the flags are compared every 30 frames.
 *
 * Items (ids 0xB0F0000 + item word) come only from the server (items_handling 7, our own included). The
 * container keeps its own message, naming the placed item when it is one of this game's, else a stand-in, and
 * gives nothing: its word carries quantity 0, and the give routines ($94:EAAB, $94:EA6C) skip such a word
 * (BofApGiveSkip). Delivery waits until the player has control (field, no menu, message, battle or fade, the
 * map unchanged for half a second) and adds the item the way $94:EA6C does: onto a stack of the same item
 * below ten, else into the first empty bag slot of the game's own bag size ($80:DBD4: 48 slots, 64 once event
 * flag 0 is set or with the Full bag option); gold adds the bag's amount from its record, capped at 999,999.
 *
 * The received-item index belongs to the save: saves/ap/<seed>-<slot>/slotN.ap.json beside the battery save
 * (written when the game saves, read when it loads), and a chunk in every save state. A new game starts at 0.
 * Loading an older save gives back what arrived after it, because its inventory went back too.
 *
 * Goal: the last Goddess phase (battle script $33) won, from the stats observer (src/bof_stats.c). */
#include "bof_ap.h"
#include "bof_ap_net.h"
#include "bof_rando_gen.h"
#include "bof_stats.h"
#include "bof_hud.h"

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "host_paths.h"
#include "mod_hook.h"
#include "mod_operand.h"
#include "snes_hud.h"
#include "snes_overlay_draw.h"
#include "snes_settings_menu.h"
#include "achievements/snes_ra.h"
#include "snes/saveload.h"
#include "snes/snes.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#endif

extern void MkDir(const char *path);   /* desktop host */

enum { kIdBase = 0xB0F0000, kKindChest = 0, kKindHidden = 1, kKindFish = 2 };
static const char kGame[] = "Breath of Fire";
static const uint16_t kStandIn = 0x003F;    /* Paper, quantity 0: the message for another game's item */
static int s_goal_script = 0x33;            /* the last Goddess phase; BOF_AP_GOAL_SCRIPT=hex (tests only) */

typedef struct ApLoc { int64_t id; uint8_t kind; uint16_t key; uint16_t vanilla; uint32_t pc24; unsigned chest_x; } ApLoc;

typedef struct Config { int enabled; char host[256]; int port; char slot[64]; char password[128]; } Config;

static Config s_cfg;
static int s_cfg_read;
static int s_active;                 /* Apply ran and the hooks are armed */
static ApLoc s_locs[kBofRandoMaxLocs];
static int s_n;
static int16_t s_chest_index[0x1000];   /* chest record offset -> s_locs index + 1 */
static int16_t s_hidden_index[0x100];
static uint8_t s_sent[kBofRandoMaxLocs];
static char s_root[256];
static int s_index;                  /* items of the server's list already in the game */
static int s_goal;
static int s_scouts_applied;

/* ---------------------------------------------------------------- settings */

static int on_word(const char *v) { return !strcmp(v, "on") || !strcmp(v, "1") || !strcmp(v, "true") || !strcmp(v, "yes"); }

static void trim(char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
    size_t i = 0;
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (i) memmove(s, s + i, n - i + 1);
}

static void unprotect(const char *b64, char *out, size_t cap)
{
    out[0] = 0;
#ifdef _WIN32
    DWORD n = 0;
    if (!CryptStringToBinaryA(b64, 0, CRYPT_STRING_BASE64, NULL, &n, NULL, NULL) || !n) return;
    BYTE *raw = (BYTE *)malloc(n);
    if (!raw) return;
    if (CryptStringToBinaryA(b64, 0, CRYPT_STRING_BASE64, raw, &n, NULL, NULL)) {
        DATA_BLOB in = { n, raw }, plain = { 0, NULL };
        if (CryptUnprotectData(&in, NULL, NULL, NULL, NULL, 0, &plain)) {
            const size_t k = plain.cbData < cap - 1 ? plain.cbData : cap - 1;
            memcpy(out, plain.pbData, k);
            out[k] = 0;
            SecureZeroMemory(plain.pbData, plain.cbData);
            LocalFree(plain.pbData);
        } else fprintf(stderr, "[ap] the stored password could not be read (saved by another Windows user?)\n");
    }
    free(raw);
#else
    (void)b64; (void)cap;
#endif
}

static void read_config(void)
{
    if (s_cfg_read) return;
    s_cfg_read = 1;
    memset(&s_cfg, 0, sizeof s_cfg);
    snprintf(s_cfg.host, sizeof s_cfg.host, "archipelago.gg");
    s_cfg.port = 38281;
    char path[1024], line[1024];
    if (snesrecomp_exe_dir_path("archipelago.ini", path, sizeof path)) {
        FILE *f = fopen(path, "rb");
        int in_section = 0;
        while (f && fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] == '[') { in_section = !strncmp(line, "[Archipelago]", 13); continue; }
            char *eq = strchr(line, '=');
            if (!in_section || !eq || line[0] == '#' || line[0] == ';') continue;
            *eq = 0;
            char *key = line, *val = eq + 1;
            trim(key); trim(val);
            if (!strcmp(key, "Enabled")) s_cfg.enabled = on_word(val);
            else if (!strcmp(key, "Host") && *val) snprintf(s_cfg.host, sizeof s_cfg.host, "%s", val);
            else if (!strcmp(key, "Port") && atoi(val) > 0) s_cfg.port = atoi(val);
            else if (!strcmp(key, "Slot")) snprintf(s_cfg.slot, sizeof s_cfg.slot, "%s", val);
            else if (!strcmp(key, "Password")) snprintf(s_cfg.password, sizeof s_cfg.password, "%s", val);
            else if (!strcmp(key, "PasswordProtected") && *val) unprotect(val, s_cfg.password, sizeof s_cfg.password);
        }
        if (f) fclose(f);
    }
    const char *e;
    if ((e = getenv("BOF_AP")) && *e) s_cfg.enabled = on_word(e);
    if ((e = getenv("BOF_AP_HOST")) && *e) snprintf(s_cfg.host, sizeof s_cfg.host, "%s", e);
    if ((e = getenv("BOF_AP_PORT")) && atoi(e) > 0) s_cfg.port = atoi(e);
    if ((e = getenv("BOF_AP_SLOT")) && *e) snprintf(s_cfg.slot, sizeof s_cfg.slot, "%s", e);
    if ((e = getenv("BOF_AP_GOAL_SCRIPT")) && *e) s_goal_script = (int)strtol(e, NULL, 16);
    if ((e = getenv("BOF_AP_PASSWORD"))) snprintf(s_cfg.password, sizeof s_cfg.password, "%s", e);
    if (s_cfg.enabled && !s_cfg.slot[0]) { fprintf(stderr, "[ap] no slot name set; Archipelago off\n"); s_cfg.enabled = 0; }
}

int BofApEnabled(void) { read_config(); return s_cfg.enabled; }

/* ---------------------------------------------------------------- toasts (HUD) */

enum { kToasts = 4 };
static struct { char text[96]; uint64_t until; } s_toast[kToasts];
static CRITICAL_SECTION s_toast_lock;
static int s_toast_ready;

static uint64_t now_ms(void) { return GetTickCount64(); }

static void toast(const char *fmt, ...)
{
    char text[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    for (char *p = text; *p; p++) *p = (char)toupper((unsigned char)*p);   /* the overlay's built-in font */
    fprintf(stderr, "[ap-toast] %s\n", text);
    if (!s_toast_ready) return;
    EnterCriticalSection(&s_toast_lock);
    memmove(&s_toast[0], &s_toast[1], sizeof s_toast[0] * (kToasts - 1));
    snprintf(s_toast[kToasts - 1].text, sizeof s_toast[0].text, "%s", text);
    s_toast[kToasts - 1].until = now_ms() + 4500;
    LeaveCriticalSection(&s_toast_lock);
}

static int draw_toasts(uint32_t *px, int stride, int w, int h)
{
    if (!s_toast_ready) return 0;
    const uint64_t t = now_ms();
    int drew = 0, row = 0;
    EnterCriticalSection(&s_toast_lock);
    for (int i = kToasts - 1; i >= 0; i--) {
        if (!s_toast[i].text[0] || s_toast[i].until < t) continue;
        const int tw = 16 * (int)strlen(s_toast[i].text), bw = tw + 12, bh = 24;
        const int x = (w - bw) / 2, y = 8 + row * (bh + 4);
        if (x < 0) continue;
        snes_ovl_fill_rect(px, stride, h, x, y, bw, bh, 0xC0000000u);
        snes_ovl_draw_text(px, stride, h, x + 6, y + 4, s_toast[i].text, 0xFFFFE9A0u, 2);
        row++;
        drew = 1;
    }
    LeaveCriticalSection(&s_toast_lock);
    return drew;
}

/* ---------------------------------------------------------------- names */

static void game_item_name(uint16_t word, char *out, size_t cap)
{
    if (g_snes && g_snes->cart) BofRandoItemName(g_snes->cart->rom, g_snes->cart->romImageSize, word, out, cap);
    else snprintf(out, cap, "item %04X", word);
}

/* "Cure" for one of ours, else the data package's name, else the number. */
static void any_item_name(int64_t item, int player, char *out, size_t cap)
{
    if (BofApNetPlayerGameIs(player, kGame) && item >= kIdBase && item < kIdBase + 0x10000) { game_item_name((uint16_t)(item - kIdBase), out, cap); return; }
    if (!BofApNetItemName(item, player, out, cap)) snprintf(out, cap, "item %lld", (long long)item);
}

/* ---------------------------------------------------------------- locations */

static int placeholder(int i, uint16_t *word)
{
    BofApNetItem it;
    uint16_t w = kStandIn;
    /* Only our own items show by name: another player's item, even a Breath of Fire one, reads "Paper" and the
     * toast says who gets it, so "You take X" never names something that leaves this game. */
    if (BofApNetScout(s_locs[i].id, &it) && it.player == BofApNetSlot() && it.item >= kIdBase && it.item < kIdBase + 0x10000) {
        w = (uint16_t)(it.item - kIdBase);
        if (BofRandoIsGold(w)) w = kStandIn;       /* a gold bag would take the container's gold path */
    }
    *word = (uint16_t)(w & 0xF0FF);              /* quantity 0: shown, never given */
    return 1;
}

int BofApChestWord(unsigned chest_x, uint16_t *word)
{
    if (!s_active) return 0;
    const int i = s_chest_index[chest_x & 0xFFF] - 1;
    return i >= 0 && placeholder(i, word);
}

int BofApHiddenWord(unsigned hidden_flag, uint16_t *word)
{
    if (!s_active) return 0;
    const int i = s_hidden_index[hidden_flag & 0xFF] - 1;
    return i >= 0 && placeholder(i, word);
}

uint32 BofApGiveSkip(CpuState *cpu, uint32 pc24)
{
    (void)cpu;
    if (!s_active || (g_ram[1] & 0x0F) != 0) return 0;
    return (pc24 & 0xFF0000u) | ((pc24 & 0xFFFF) == 0xEAABu ? 0xEAB8u : 0xEA7Bu);   /* CLC; RTL */
}

static void apply_fish_operands(void)
{
    for (int i = 0; i < s_n; i++)
        if (s_locs[i].kind == kKindFish) {
            uint16_t w;
            placeholder(i, &w);
            snes_mod_operand_set(s_locs[i].pc24, w);
        }
}

static int flag_set(const ApLoc *l)
{
    const unsigned base = l->kind == kKindChest ? 0x5400u : l->kind == kKindHidden ? 0x54D0u : 0x5480u;
    return (g_ram[base + l->key / 8] >> (l->key % 8)) & 1;
}

static void scan_checks(void)
{
    int64_t ids[64];
    int n = 0;
    for (int i = 0; i < s_n && n < 64; i++) {
        if (s_sent[i] || !flag_set(&s_locs[i])) continue;
        s_sent[i] = 1;
        ids[n++] = s_locs[i].id;
        BofApNetItem it;
        if (BofApNetScout(s_locs[i].id, &it) && it.player != BofApNetSlot() && BofApNetSlot()) {
            char item[64], who[64];
            any_item_name(it.item, it.player, item, sizeof item);
            if (!BofApNetPlayerName(it.player, who, sizeof who)) snprintf(who, sizeof who, "player %d", it.player);
            toast("Sent %s to %s", item, who);
        }
    }
    if (n) {
        BofApNetCheckLocations(ids, n);
        fprintf(stderr, "[ap] %d location(s) checked\n", n);
    }
}

/* ---------------------------------------------------------------- delivery */

static int player_has_control(void)
{
    static int last_map = -1, still;
    const int map = g_ram[0x0C8E] | g_ram[0x0C8F] << 8;
    const int free_now = BofStatsInGame() && g_ram[0x0101] == 2 && !g_ram[0x0C89] && !(g_ram[0x0088] & 0x80) &&
                         !g_ram[0x0C8A] && BofHudPictureVisible();
    if (!free_now || map != last_map) { still = 0; last_map = map; return 0; }
    return ++still >= 30;
}

static int bag_last_slot(void)
{
    if ((g_ram[0x5480] & 1) || snes_mod_hook_is_armed(0x80DBDAu)) return 0x3E;   /* event flag 0, or Full bag */
    return 0x2F;
}

/* 1 when given, 0 when the bag is full. */
static int give(uint16_t word)
{
    const uint8_t *rom = g_snes->cart->rom;
    if (BofRandoIsGold(word)) {
        const uint32_t rec = 0x27u * 0x8000u + (0xF200u - 0x8000u) + (word & 0xFF) * 14u;
        const uint32_t add = rom[rec + 9] | rom[rec + 10] << 8;
        uint32_t g = g_ram[0x5020] | g_ram[0x5021] << 8 | (uint32_t)g_ram[0x5022] << 16;
        g = g + add > 999999u ? 999999u : g + add;
        g_ram[0x5020] = (uint8_t)g; g_ram[0x5021] = (uint8_t)(g >> 8); g_ram[0x5022] = (uint8_t)(g >> 16);
        return 1;
    }
    const int last = bag_last_slot();
    /* $80:DAD8: a stack of the same item (category 0, id below $20) with room */
    if (((word >> 12) & 3) == 0 && (word & 0x7F) < 0x20)
        for (int s = 0; s <= last; s++) {
            const unsigned a = 0x5140u + 2u * (unsigned)s;
            const uint16_t have = (uint16_t)(g_ram[a] | g_ram[a + 1] << 8);
            if (!(have & 0x0F00) || (have & 0x307F) != (word & 0x307F)) continue;
            if (((have >> 8) & 0x0F) + 1 >= 10) continue;
            g_ram[a + 1] = (uint8_t)(g_ram[a + 1] + 1);
            return 1;
        }
    /* $80:DABF: the first empty slot */
    for (int s = 0; s <= last; s++) {
        const unsigned a = 0x5140u + 2u * (unsigned)s;
        if (g_ram[a + 1] & 0x0F) continue;
        const uint16_t w = (uint16_t)((word & 0xF0FF) | 0x0100);
        g_ram[a] = (uint8_t)w; g_ram[a + 1] = (uint8_t)(w >> 8);
        return 1;
    }
    return 0;
}

static void deliver(void)
{
    static uint32_t next_frame;
    static int full_told = -1;
    if ((uint32_t)snes_frame_counter < next_frame) return;
    if (s_index >= BofApNetReceivedCount() || !player_has_control()) return;
    BofApNetItem it;
    if (!BofApNetReceived(s_index, &it)) return;
    if (it.item < kIdBase || it.item >= kIdBase + 0x10000) {
        fprintf(stderr, "[ap] item %lld is not one of this game's; skipped\n", (long long)it.item);
        s_index++;
        return;
    }
    const uint16_t word = (uint16_t)(it.item - kIdBase);
    if (!give(word)) {
        if (full_told != s_index) { toast("Bag full: make room for the next item"); full_told = s_index; }
        next_frame = (uint32_t)snes_frame_counter + 120;
        return;
    }
    char name[48], who[64];
    game_item_name(word, name, sizeof name);
    if (it.player && it.player != BofApNetSlot() && BofApNetPlayerName(it.player, who, sizeof who)) toast("Got %s from %s", name, who);
    else toast("Got %s", name);
    fprintf(stderr, "[ap] delivered #%d %04X %s\n", s_index, word, name);
    s_index++;
    next_frame = (uint32_t)snes_frame_counter + 20;
}

/* ---------------------------------------------------------------- the index with the save */

static int root_path(const char *file, char *out, size_t cap)
{
    char rel[400];
    snprintf(rel, sizeof rel, "%s/%s", s_root, file);
    return snesrecomp_exe_dir_path(rel, out, cap);
}

static void slot_write(int slot)
{
    char name[32], path[1024];
    snprintf(name, sizeof name, "slot%d.ap.json", slot);
    if (!root_path(name, path, sizeof path)) return;
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "{\"received_index\": %d, \"goal\": %s}\n", s_index, s_goal ? "true" : "false");
    fclose(f);
}

static void slot_read(int slot)
{
    char name[32], path[1024], buf[256] = "";
    snprintf(name, sizeof name, "slot%d.ap.json", slot);
    s_index = 0;
    if (!root_path(name, path, sizeof path)) return;
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "[ap] no %s: this save has had no items yet\n", name); return; }
    const size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    const char *p = strstr(buf, "\"received_index\"");
    if (p && (p = strchr(p, ':'))) s_index = atoi(p + 1);
    if (strstr(buf, "\"goal\": true")) s_goal = 1;
    fprintf(stderr, "[ap] %s: received index %d\n", name, s_index);
}

static void on_event(const BofEvent *ev)
{
    if (!s_active) return;
    switch (ev->kind) {
    case kBofEv_GameStarted: if (ev->a == 1) { s_index = 0; memset(s_sent, 0, sizeof s_sent); } break;
    case kBofEv_SlotLoaded:  slot_read(ev->a); memset(s_sent, 0, sizeof s_sent); break;
    case kBofEv_SlotSaved:   slot_write(ev->a); break;
    case kBofEv_TimelineJump: memset(s_sent, 0, sizeof s_sent); break;
    case kBofEv_BattleEnd:
        if (ev->a == s_goal_script && ev->b == kBofOutcome_Won && !s_goal) {
            s_goal = 1;
            BofApNetGoal();
            toast("Goal complete");
        }
        break;
    default: break;
    }
}

enum { kStateMagic = 0x53504142u /* "BAPS" */, kStateEnd = 0x45504142u /* "BAPE" */ };

void BofApStateSave(struct SaveLoadInfo *sli)
{
    if (!s_active || RtlIsRollbackSave()) return;
    uint32_t chunk[4] = { kStateMagic, (uint32_t)s_index, (uint32_t)s_goal, kStateEnd };
    sli->func(sli, chunk, sizeof chunk);
}

void BofApStateLoad(struct SaveLoadInfo *sli)
{
    const size_t left = RtlStateBytesRemaining(sli);
    if (left == SIZE_MAX || left < 16) return;   /* a state without the chunk: keep the index */
    uint32_t head = 0;
    if (!sli->peek || !sli->peek(sli, 0, &head, sizeof head) || head != kStateMagic) return;
    uint32_t chunk[4];
    sli->func(sli, chunk, sizeof chunk);
    if (chunk[3] != kStateEnd) { RtlStateStreamFail(sli); return; }
    if (!RtlIsRollbackLoad() && s_active) {
        s_index = (int)chunk[1];
        s_goal = (int)chunk[2] || s_goal;
        fprintf(stderr, "[ap] state loaded: received index %d\n", s_index);
    }
}

size_t BofApStateTail(const void *data, size_t size)
{
    if (!data || size < 16) return 0;
    uint32_t chunk[4];
    memcpy(chunk, (const uint8_t *)data + size - 16, 16);
    return chunk[0] == kStateMagic && chunk[3] == kStateEnd ? 16 : 0;
}

/* ---------------------------------------------------------------- start */

static void sanitize(const char *in, char *out, size_t cap)
{
    size_t n = 0;
    for (; *in && n + 1 < cap; in++) out[n++] = (isalnum((unsigned char)*in) || *in == '-' || *in == '_') ? *in : '_';
    out[n] = 0;
}

static void make_dirs(const char *rel)
{
    char partial[400], path[1024];
    for (size_t i = 0; rel[i]; i++)
        if (rel[i] == '/') {
            snprintf(partial, sizeof partial, "%.*s", (int)i, rel);
            if (snesrecomp_exe_dir_path(partial, path, sizeof path)) MkDir(path);
        }
    if (snesrecomp_exe_dir_path(rel, path, sizeof path)) MkDir(path);
}

static void load_uuid(char *out, size_t cap)
{
    char path[1024];
    make_dirs("saves/ap");
    if (snesrecomp_exe_dir_path("saves/ap/uuid.txt", path, sizeof path)) {
        FILE *f = fopen(path, "rb");
        if (f) {
            if (fgets(out, (int)cap, f)) { out[strcspn(out, "\r\n")] = 0; fclose(f); if (out[0]) return; }
            else fclose(f);
        }
        srand((unsigned)time(NULL) ^ (unsigned)GetCurrentProcessId());
        snprintf(out, cap, "%08x%08x%08x%08x", rand() << 16 ^ rand(), rand() << 16 ^ rand(), rand() << 16 ^ rand(), rand() << 16 ^ rand());
        if ((f = fopen(path, "wb"))) { fprintf(f, "%s\n", out); fclose(f); }
    }
}

void BofApApply(void)
{
    static int applied;
    if (applied) return;
    applied = 1;
    if (!BofApEnabled()) return;
    if (!g_snes || !g_snes->cart || !g_snes->cart->rom) { fprintf(stderr, "[ap] no ROM image yet; Archipelago off\n"); return; }
    static BofRandoLoc locs[kBofRandoMaxLocs];
    const int n = BofRandoLocate(g_snes->cart->rom, g_snes->cart->romImageSize, locs, kBofRandoMaxLocs);
    if (n <= 0) { fprintf(stderr, "[ap] the chest tables are not where the USA ROM has them; Archipelago off\n"); return; }
    const BofRandoOptions all = { 1, 1, 1, 0 };   /* hidden, fishing, traps */
    static int64_t ids[kBofRandoMaxLocs];
    s_n = 0;
    for (int i = 0; i < n; i++) {
        if (!BofRandoEligible(&locs[i], &all)) continue;
        ApLoc *l = &s_locs[s_n];
        l->kind = locs[i].kind == kBofLocChest ? kKindChest : locs[i].kind == kBofLocHidden ? kKindHidden : kKindFish;
        l->key = locs[i].flag;
        l->vanilla = locs[i].vanilla;
        l->pc24 = locs[i].pc24;
        l->id = kIdBase + ((int64_t)l->kind << 12) + l->key;
        if (l->kind == kKindChest) { l->chest_x = (locs[i].off - 4 - 0x52000u) & 0xFFF; s_chest_index[l->chest_x] = (int16_t)(s_n + 1); }
        if (l->kind == kKindHidden) s_hidden_index[l->key & 0xFF] = (int16_t)(s_n + 1);
        ids[s_n] = l->id;
        s_n++;
    }
    BofApNetSetScoutList(ids, s_n);

    BofApNetConfig nc;
    memset(&nc, 0, sizeof nc);
    snprintf(nc.host, sizeof nc.host, "%s", s_cfg.host);
    nc.port = s_cfg.port;
    snprintf(nc.slot, sizeof nc.slot, "%s", s_cfg.slot);
    snprintf(nc.password, sizeof nc.password, "%s", s_cfg.password);
    snprintf(nc.game, sizeof nc.game, "%s", kGame);
    nc.version[0] = 0; nc.version[1] = 6; nc.version[2] = 8;
    load_uuid(nc.uuid, sizeof nc.uuid);
    BofApNetStart(&nc);
    SecureZeroMemory(s_cfg.password, sizeof s_cfg.password);
    SecureZeroMemory(nc.password, sizeof nc.password);

    /* The save folder belongs to the room: wait briefly for its seed name, else use the last one seen. */
    char seed[96] = "", slot[64], last_path[1024], cache[64];
    sanitize(s_cfg.slot, slot, sizeof slot);
    snprintf(cache, sizeof cache, "saves/ap/last-%s.txt", slot);
    if (BofApNetWaitRoom(5000, seed, sizeof seed) && seed[0]) {
        if (snesrecomp_exe_dir_path(cache, last_path, sizeof last_path)) { FILE *f = fopen(last_path, "wb"); if (f) { fprintf(f, "%s\n", seed); fclose(f); } }
    } else if (snesrecomp_exe_dir_path(cache, last_path, sizeof last_path)) {
        FILE *f = fopen(last_path, "rb");
        if (f) { if (fgets(seed, sizeof seed, f)) seed[strcspn(seed, "\r\n")] = 0; fclose(f); }
        fprintf(stderr, "[ap] no answer from the server yet; using %s\n", seed[0] ? seed : "an offline folder");
    }
    char sseed[96];
    sanitize(seed[0] ? seed : "offline", sseed, sizeof sseed);
    snprintf(s_root, sizeof s_root, "saves/ap/%s-%s", sseed, slot);
    s_active = 1;
    static const uint32 kHooks[] = { 0x87940Fu, 0x87A2B1u, 0x94EAABu, 0x94EA6Cu };
    for (size_t i = 0; i < sizeof kHooks / sizeof kHooks[0]; i++)
        if (!snes_mod_hook_arm(kHooks[i], true)) { fprintf(stderr, "[ap] no mod_hook at $%06X in this build; Archipelago off\n", (unsigned)kHooks[i]); s_active = 0; BofApNetStop(); return; }
    apply_fish_operands();
    fprintf(stderr, "[ap] %d locations; saves in %s\n", s_n, s_root);
}

static void status_text(void *ud, int value, char *out, size_t cap)
{
    (void)ud; (void)value;
    char s[160];
    BofApNetStatus(s, sizeof s);
    for (char *p = s; *p; p++) *p = (char)toupper((unsigned char)*p);
    snprintf(out, cap, "%.40s", s);
}
static int zero_get(void *ud) { (void)ud; return 0; }

void BofApOnMachineReady(void)
{
    if (!s_active) return;
    static const uint32 kHooks[] = { 0x87940Fu, 0x87A2B1u, 0x94EAABu, 0x94EA6Cu };
    for (size_t i = 0; i < sizeof kHooks / sizeof kHooks[0]; i++)
        if (!snes_mod_hook_arm(kHooks[i], true)) fprintf(stderr, "[ap] no mod_hook at $%06X in this build\n", (unsigned)kHooks[i]);
    make_dirs(s_root);
    if (!RtlSetSaveBaseRoot(s_root)) fprintf(stderr, "[ap] could not use %s for saves\n", s_root);
    SnesRa_SetBlocked("Achievements are off in an Archipelago game");
    InitializeCriticalSection(&s_toast_lock);
    s_toast_ready = 1;
    snes_hud_register_draw(draw_toasts);
    BofStatsListen(on_event);

    SnesSettingItem it;
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Header;
    it.label = "ARCHIPELAGO";
    snes_settings_menu_add(&it);
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Info;
    it.label = "STATUS";
    it.get = zero_get;
    it.value_text = status_text;
    it.help = "The connection to the Archipelago room. Server, slot and password are set in the launcher.";
    snes_settings_menu_add(&it);
}

void BofApBeforeFrame(void)
{
    if (!s_active) return;
    static int last_state = -1;
    char st[160];
    const int state = BofApNetStatus(st, sizeof st);
    if (state != last_state) {
        if (state == kBofApNet_Connected || state == kBofApNet_Refused || last_state == kBofApNet_Connected) toast("AP: %s", st);
        last_state = state;
    }
    if (!s_scouts_applied && state == kBofApNet_Connected) {
        BofApNetItem it;
        if (s_n && BofApNetScout(s_locs[0].id, &it)) { apply_fish_operands(); s_scouts_applied = 1; }
    }
    if (!BofStatsInGame()) return;
    if (snes_frame_counter % 30 == 0) scan_checks();
    deliver();
}

void BofApOnShutdown(void)
{
    if (s_active) BofApNetStop();
}
