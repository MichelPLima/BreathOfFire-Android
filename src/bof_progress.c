/*
 * Progress recorder: part of the playtest diagnostics (src/bof_playtest.c), on whenever they are
 * (BOF_PROGRESS=off turns only this part off, for A/B tests). Writes diagnostics/progress-<t>.txt, one line per
 * event, "<frame> <KIND> <map> <x> <y> <details>" (map $0C8E, x $0C94, y $0C96; frame = the frame counter):
 *
 *   FLAG    + or - fam:flag $addr.bit [label]: every bit change, diffed once a real frame, in the event and
 *           progress flags: $7E:5400-$543F chests (C), $5440-$547F (X, unnamed), $5480-$54BF story flags (E),
 *           $54C0-$54CF (F2), $54D0-$54DF hidden spots (H) and $54E0-$54FF object flags (B). ($0C84-$0C87,
 *           the "temporary chapter flags", count every frame on the title and are left out.) Labels: chests and hidden spots from the ROM's own lists (vanilla
 *           item, map, x, y), a few verified story flags (joins, fusions, shrines), and the static setter from
 *           flags.csv (family, flag, set site) when that file is in the diagnostics folder or BOF_FLAGS_CSV
 *           names it. The CSV is read at run time only and never ships.
 *   DRAGON  an E flag 0x10-0x1C set (0x10-0x13 Karn's fusions, 0x14-0x1C dragon shrines), beside its FLAG line.
 *   GIVE    the common give routines: $94:EAAB (stack or new slot) and $94:EA6C (count in place: fishing, battle
 *           drops) with the item word in $00/$01 and its name from the ROM, and $87:FE04 (gold bag, amount in X).
 *           from=$bb:aaaa is the call site, read from the return frame on the stack, so NPC gift sites show.
 *   INV     an inventory word ($7E:5140 + 2*slot, 0x3E slots) changed: catches gives that do not use the
 *           routines above (the many STA $5140,X sites), sales and use.
 *   GOLD    the 24-bit gold at $7E:5020 changed (+/- and the new total).
 *   PARTY   a roster byte $7E:5038-$503F changed (a lead, not verified); PARTYOP an op of the party table at
 *           $84:EB3A (A = op; e.g. 0x10 Ox joins) with its call site.
 *   STORY   the chapter byte $0C8B changed.
 *   MAP     the map changed (from the old one; the line's own map is the new one).
 *   SHOP    a buy ($87:FA96, item word in $00/$01) in shop $0E0E.
 *   BATTLE  start (formation, script $0F00, background $0C88) and end (won when no enemy stands, else lost/fled),
 *           from $0088 bit 7; FORMATION the id the game picked at $94:F2FC (random and scripted alike).
 *   TEXT    a message opens: $80:B4D0, the id adjust every field message path calls first (X = message id),
 *           with the call site (the message path). SCRIPTFLAG: the event-script op $85:9647 that sets a flag,
 *           with the script pointer ($90:Y) and its flag operand, which ties a flag to the script that set it.
 *   LOAD / JUMP  WRAM moved under the game (a slot load, title, reset, state load or rewind): the snapshot is
 *           taken again without logging the difference.
 *
 * Read-only: the hooks are mod_hooks that return 0 and write nothing, armed only while the recorder is on, and
 * they log real frames only (run-ahead's speculative frames are skipped). tools/progress_summary.py summarises a
 * file.
 */
#include "bof_progress.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "host_paths.h"
#include "desktop/host_api.h"
#include "snes/snes.h"
#include "bof_rando_gen.h"
#include "bof_stats.h"

extern Snes *g_snes;

enum {
    kHookGive = 0x94EAABu, kHookGiveCount = 0x94EA6Cu, kHookGold = 0x87FE04u, kHookShop = 0x87FA96u,
    kHookParty = 0x84EB3Au, kHookScriptFlag = 0x859647u, kHookMessage = 0x80B4D0u, kHookFormation = 0x94F2FCu,
};
enum { kFlagBase = 0x5400, kFlagBytes = 0x100, kTBase = 0x0C84, kTBytes = 4, kInvBase = 0x5140, kInvSlots = 0x3E,
       kRosterBase = 0x5038, kRosterBytes = 8 };

static int s_on;
static FILE *s_f;
static int s_dirty;
static int s_synced;
static int s_resync;
static uint32_t s_last_frame;
static uint64_t s_loads;
static uint8_t s_flags[kFlagBytes], s_roster[kRosterBytes], s_chapter;
static uint16_t s_inv[kInvSlots];
static uint32_t s_gold;
static int s_battle, s_formation = -1;
static unsigned s_map;
static char *s_label[(kFlagBytes + kTBytes) * 8];   /* by bit index: ($5400 block, then $0C84 block) */

static unsigned Map(void) { return g_ram[0x0C8E] | g_ram[0x0C8F] << 8; }
static unsigned PosX(void) { return g_ram[0x0C94] | g_ram[0x0C95] << 8; }
static unsigned PosY(void) { return g_ram[0x0C96] | g_ram[0x0C97] << 8; }
static int InGame(void) { return memcmp(&g_ram[0x5002], "CAPCOM!!", 8) == 0; }
static int Live(void) { return s_on && s_f && snesrecomp_host_frame_is_live(); }

static void Line(const char *kind, const char *fmt, ...)
{
    if (!s_f) return;
    fprintf(s_f, "%u %s %03X %u %u ", (unsigned)snes_frame_counter, kind, Map(), PosX(), PosY());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(s_f, fmt, ap);
    va_end(ap);
    fputc('\n', s_f);
    s_dirty = 1;
}

static const uint8_t *Rom(size_t *size)
{
    if (!g_snes || !g_snes->cart || !g_snes->cart->rom) return NULL;
    *size = g_snes->cart->romImageSize;
    return g_snes->cart->rom;
}

static void ItemName(uint16_t word, char *out, size_t cap)
{
    size_t size;
    const uint8_t *rom = Rom(&size);
    if (!rom) { snprintf(out, cap, "#%04X", word); return; }
    BofRandoItemName(rom, size, word, out, cap);
}

/* Bit index of $addr.bit in s_label, or -1 when the address is not watched. */
static int BitIndex(unsigned addr, unsigned bit)
{
    if (addr >= kFlagBase && addr < kFlagBase + kFlagBytes) return (int)((addr - kFlagBase) * 8 + bit);
    if (addr >= kTBase && addr < kTBase + kTBytes) return (int)((kFlagBytes + addr - kTBase) * 8 + bit);
    return -1;
}

static void Family(unsigned addr, unsigned bit, const char **fam, unsigned *flag)
{
    struct { unsigned lo, hi; const char *fam; } const k[] = {
        { 0x5400, 0x5440, "C" }, { 0x5440, 0x5480, "X" }, { 0x5480, 0x54C0, "E" }, { 0x54C0, 0x54D0, "F2" },
        { 0x54D0, 0x54E0, "H" }, { 0x54E0, 0x5500, "B" }, { 0x0C84, 0x0C88, "T" },
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++)
        if (addr >= k[i].lo && addr < k[i].hi) { *fam = k[i].fam; *flag = (addr - k[i].lo) * 8 + bit; return; }
    *fam = "?"; *flag = 0;
}

static void AddLabel(int idx, const char *text)
{
    if (idx < 0) return;
    char *old = s_label[idx];
    const size_t n = (old ? strlen(old) + 3 : 0) + strlen(text) + 1;
    char *s = malloc(n);
    if (!s) return;
    if (old) snprintf(s, n, "%s; %s", old, text); else snprintf(s, n, "%s", text);
    free(old);
    s_label[idx] = s;
}

/* Chests and hidden spots: the ROM's own lists (the randomizer's locator), vanilla item and where. */
static int LabelsFromRom(void)
{
    size_t size;
    const uint8_t *rom = Rom(&size);
    if (!rom) return 0;
    static BofRandoLoc locs[kBofRandoMaxLocs];
    const int n = BofRandoLocate(rom, size, locs, kBofRandoMaxLocs);
    int done = 0;
    for (int i = 0; i < n; i++) {
        const BofRandoLoc *l = &locs[i];
        unsigned base;
        if (l->kind == kBofLocChest) base = 0x5400;
        else if (l->kind == kBofLocHidden) base = 0x54D0;
        else continue;   /* fishing flags are story flags, labelled by the CSV */
        char name[32], text[96];
        BofRandoItemName(rom, size, l->vanilla, name, sizeof name);
        snprintf(text, sizeof text, "%s %s map %03X (%u,%u)", l->kind == kBofLocChest ? "chest" : "hidden",
                 name, l->map, l->x, l->y);
        const int idx = BitIndex(base + l->flag / 8, l->flag % 8);
        if (idx >= 0 && !s_label[idx]) { AddLabel(idx, text); done++; }
    }
    return done;
}

/* Story flags verified in docs/research/design-rando.md (set sites checked). */
static void LabelsBuiltIn(void)
{
    static const struct { unsigned flag; const char *text; } k[] = {
        { 0x3F, "Nina joins" }, { 0x6C, "Karn joins" }, { 0x86, "Ox joins" }, { 0x93, "Bleu joins" },
        { 0x1D, "Adult Nina joins" }, { 0x4A, "KngKey" }, { 0x98, "B.Rang" }, { 0xB2, "used SkyKey" },
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) AddLabel(BitIndex(0x5480 + k[i].flag / 8, k[i].flag % 8), k[i].text);
}

/* flags.csv: family,flag,set_by_address,map,flag_byte,bit,note (flag_byte like 7E5487). */
static int LabelsFromCsv(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[512];
    int rows = 0;
    while (fgets(line, sizeof line, f)) {
        char *col[7] = {0};
        int nc = 0;
        for (char *p = line; nc < 7; ) {
            col[nc++] = p;
            char *c = strchr(p, ',');
            if (!c) break;
            *c = 0;
            p = c + 1;
        }
        if (nc < 6) continue;
        unsigned byte, bit;
        if (sscanf(col[4], "%x", &byte) != 1 || sscanf(col[5], "%u", &bit) != 1 || bit > 7) continue;
        char text[96];
        snprintf(text, sizeof text, "%s %s @%s", col[0], col[1][0] ? col[1] : "dyn", col[2]);
        AddLabel(BitIndex(byte & 0xFFFF, bit), text);
        rows++;
    }
    fclose(f);
    return rows;
}

static void Snapshot(void)
{
    memcpy(s_flags, &g_ram[kFlagBase], kFlagBytes);
    memcpy(s_roster, &g_ram[kRosterBase], kRosterBytes);
    for (int i = 0; i < kInvSlots; i++) s_inv[i] = (uint16_t)(g_ram[kInvBase + i * 2] | g_ram[kInvBase + i * 2 + 1] << 8);
    s_gold = g_ram[0x5020] | g_ram[0x5021] << 8 | (uint32_t)g_ram[0x5022] << 16;
    s_chapter = g_ram[0x0C8B];
    s_map = Map();
    s_synced = 1;
}

static void DiffBits(const uint8_t *was, unsigned base, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        const uint8_t now = g_ram[base + i], ch = (uint8_t)(now ^ was[i]);
        if (!ch) continue;
        for (unsigned b = 0; b < 8; b++) {
            if (!(ch & (1u << b))) continue;
            const char *fam;
            unsigned flag;
            Family(base + i, b, &fam, &flag);
            const int idx = BitIndex(base + i, b);
            const char *label = idx >= 0 && s_label[idx] ? s_label[idx] : "";
            const int set = (now >> b) & 1;
            Line("FLAG", "%c %s:0x%02X $%04X.%u%s%s%s", set ? '+' : '-', fam, flag, base + i, b,
                 *label ? " [" : "", label, *label ? "]" : "");
            if (set && !strcmp(fam, "E") && flag >= 0x10 && flag <= 0x1C)
                Line("DRAGON", "E:0x%02X %s", flag, flag <= 0x13 ? "fusion" : "shrine");
        }
    }
}

static void OnStatsEvent(const BofEvent *ev)
{
    if (ev->kind == kBofEv_SlotLoaded || ev->kind == kBofEv_TitleBoot || ev->kind == kBofEv_TimelineJump ||
        ev->kind == kBofEv_GameStarted)
        s_resync = 1;
}

static void ArmHooks(void)
{
    static const uint32 hooks[] = { kHookGive, kHookGiveCount, kHookGold, kHookShop, kHookParty, kHookScriptFlag,
                                    kHookMessage, kHookFormation };
    for (size_t i = 0; i < sizeof hooks / sizeof hooks[0]; i++)
        if (!snes_mod_hook_arm(hooks[i], true))
            fprintf(stderr, "[progress] no mod_hook at $%06X in this build\n", (unsigned)hooks[i]);
}

static void Close(void)
{
    if (s_f) { fflush(s_f); fclose(s_f); s_f = NULL; }
}

void BofProgressOpen(const char *dir, long long session)
{
    const char *e = getenv("BOF_PROGRESS");
    if (e && (!strcmp(e, "off") || !strcmp(e, "0"))) return;
    char path[1200];
    snprintf(path, sizeof path, "%s/progress-%lld.txt", dir, session);
    s_f = fopen(path, "w");
    if (!s_f) return;
    s_on = 1;
    fprintf(s_f, "# progress recorder, session %lld: frame KIND map x y details (src/bof_progress.c)\n", session);
    LabelsBuiltIn();
    const char *csv = getenv("BOF_FLAGS_CSV");
    char def[1200];
    if (!csv || !*csv) { snprintf(def, sizeof def, "%s/flags.csv", dir); csv = def; }
    const int rows = LabelsFromCsv(csv);
    if (rows >= 0) fprintf(s_f, "# flag labels: %d rows from %s\n", rows, csv);
    else fprintf(s_f, "# flag labels: no flags.csv (put one in the diagnostics folder or set BOF_FLAGS_CSV)\n");
    BofStatsListen(OnStatsEvent);
    ArmHooks();
    atexit(Close);
}

void BofProgressOnMachineReady(void)
{
    if (!s_on) return;
    ArmHooks();   /* again, now the machine exists, like every other hook in this port */
    const int n = LabelsFromRom();
    if (s_f) { fprintf(s_f, "# chest/hidden labels from the ROM lists: %d\n", n); fflush(s_f); }
}

void BofProgressFlush(void)
{
    if (s_f) { fflush(s_f); s_dirty = 0; }
}

void BofProgressFrame(void)
{
    if (!s_on || !s_f) return;
    const uint32_t frame = (uint32_t)snes_frame_counter;
    const uint64_t loads = RtlStateLoadCount();
    const int jumped = (s_last_frame && frame != s_last_frame + 1) || loads != s_loads;
    s_last_frame = frame;
    s_loads = loads;
    const int in_game = InGame();
    if (!in_game) { s_synced = 0; s_battle = 0; goto out; }
    if (!s_synced || jumped || s_resync) {
        Line(s_synced ? "JUMP" : "LOAD", "chapter %u gold %u", g_ram[0x0C8B],
             g_ram[0x5020] | g_ram[0x5021] << 8 | (uint32_t)g_ram[0x5022] << 16);
        s_resync = 0;
        Snapshot();
        s_battle = g_ram[0x0088] & 0x80;
        goto out;
    }
    if (memcmp(s_flags, &g_ram[kFlagBase], kFlagBytes)) DiffBits(s_flags, kFlagBase, kFlagBytes);
    if (Map() != s_map) Line("MAP", "from %03X", s_map);
    for (int i = 0; i < kRosterBytes; i++)
        if (g_ram[kRosterBase + i] != s_roster[i])
            Line("PARTY", "$%04X %02X->%02X", kRosterBase + i, s_roster[i], g_ram[kRosterBase + i]);
    for (int i = 0; i < kInvSlots; i++) {
        const uint16_t w = (uint16_t)(g_ram[kInvBase + i * 2] | g_ram[kInvBase + i * 2 + 1] << 8);
        if (w == s_inv[i]) continue;
        char a[32] = "-", b[32] = "-";
        if (s_inv[i]) ItemName(s_inv[i], a, sizeof a);
        if (w) ItemName(w, b, sizeof b);
        Line("INV", "slot %u %04X->%04X \"%s\"->\"%s\"", i, s_inv[i], w, a, b);
    }
    const uint32_t gold = g_ram[0x5020] | g_ram[0x5021] << 8 | (uint32_t)g_ram[0x5022] << 16;
    if (gold != s_gold) Line("GOLD", "%+ld total %u", (long)gold - (long)s_gold, gold);
    if (g_ram[0x0C8B] != s_chapter) Line("STORY", "chapter %u->%u", s_chapter, g_ram[0x0C8B]);
    const int battle = g_ram[0x0088] & 0x80;
    if (battle && !s_battle) {
        Line("BATTLE", "start formation %02X script %02X bg %02X", s_formation & 0xFF, g_ram[0x0F00], g_ram[0x0C88]);
    } else if (!battle && s_battle) {
        Line("BATTLE", "end %s formation %02X", (g_ram[0x0F27] & 0x0F) == 0 ? "won" : "lost/fled", s_formation & 0xFF);
        s_formation = -1;
    }
    s_battle = battle;
    Snapshot();
out:
    if (s_dirty) BofProgressFlush();
}

void BofProgressFormation(unsigned formation)
{
    if (!Live()) return;
    s_formation = (int)(formation & 0xFF);
    Line("FORMATION", "%02X script %02X", s_formation, g_ram[0x0F00]);
}

/* ---- hooks: observe only, return 0, write nothing ------------------------------------------------------- */

/* Call site from the return frame on top of the stack: JSL pushed PB, PCH, PCL (pc of the JSL + 3), JSR PCH,
 * PCL (pc + 2). */
static uint32_t CallSite(const CpuState *cpu, int jsl)
{
    const unsigned s = cpu->S;
    const unsigned ret = g_ram[(s + 1) & 0xFFFF] | g_ram[(s + 2) & 0xFFFF] << 8;
    const unsigned bank = jsl ? g_ram[(s + 3) & 0xFFFF] : cpu->PB;
    return (uint32_t)bank << 16 | ((ret - (jsl ? 3u : 2u)) & 0xFFFF);
}

static uint16_t DpWord(const CpuState *cpu, unsigned off)
{
    const unsigned a = (cpu->D + off) & 0xFFFF;
    return (uint16_t)(g_ram[a] | g_ram[(a + 1) & 0xFFFF] << 8);
}

static uint32 GiveCommon(CpuState *cpu, const char *via)
{
    if (!Live()) return 0;
    const uint16_t w = DpWord(cpu, 0);
    char name[32];
    ItemName(w, name, sizeof name);
    const uint32_t from = CallSite(cpu, 1);
    Line("GIVE", "%04X \"%s\" via=%s from=$%02X:%04X", w, name, via, (unsigned)(from >> 16), (unsigned)(from & 0xFFFF));
    return 0;
}

uint32 BofProgGive(CpuState *cpu, uint32 pc24) { (void)pc24; return GiveCommon(cpu, "EAAB"); }
uint32 BofProgGiveCount(CpuState *cpu, uint32 pc24) { (void)pc24; return GiveCommon(cpu, "EA6C"); }

/* $87:FE04 STX $00: X = the gold amount (chest gold bags); reached by JSR. */
uint32 BofProgGold(CpuState *cpu, uint32 pc24)
{
    (void)pc24;
    if (!Live()) return 0;
    const uint32_t from = CallSite(cpu, 0);
    Line("GIVE", "gold %u via=FE04 from=$%02X:%04X", cpu->X & 0xFFFF, (unsigned)(from >> 16), (unsigned)(from & 0xFFFF));
    return 0;
}

/* $87:FA96: the bought item word in $00/$01 (JSR from $87:DF76); shop number $0E0E. */
uint32 BofProgShopBuy(CpuState *cpu, uint32 pc24)
{
    (void)pc24;
    if (!Live()) return 0;
    const uint16_t w = DpWord(cpu, 0);
    char name[32];
    ItemName(w, name, sizeof name);
    Line("SHOP", "shop %u buy %04X \"%s\"", g_ram[0x0E0E], w, name);
    return 0;
}

/* $84:EB3A: A (low byte) = the party op; reached by JSL. */
uint32 BofProgPartyOp(CpuState *cpu, uint32 pc24)
{
    (void)pc24;
    if (!Live()) return 0;
    const uint32_t from = CallSite(cpu, 1);
    Line("PARTYOP", "op %02X from=$%02X:%04X", cpu->A & 0xFF, (unsigned)(from >> 16), (unsigned)(from & 0xFFFF));
    return 0;
}

/* $85:9647 TYX; LDA $90:0002,X: Y = the event script pointer in bank $90, its operand byte = the flag. */
uint32 BofProgScriptFlag(CpuState *cpu, uint32 pc24)
{
    (void)pc24;
    if (!Live()) return 0;
    const unsigned y = cpu->Y & 0xFFFF;
    size_t size;
    const uint8_t *rom = Rom(&size);
    int flag = -1;
    if (rom && y + 2 >= 0x8000) {
        const size_t off = 0x10u * 0x8000u + (y + 2 - 0x8000u);
        if (off < size) flag = rom[off];
    }
    Line("SCRIPTFLAG", "E:0x%02X script=$90:%04X", flag & 0xFF, y);
    return 0;
}

/* $80:B4D0: the message id adjust every field message path calls first (JSR), X = the message id. */
uint32 BofProgMessage(CpuState *cpu, uint32 pc24)
{
    (void)pc24;
    if (!Live()) return 0;
    const uint32_t from = CallSite(cpu, 0);
    Line("TEXT", "%04X from=$%02X:%04X", cpu->X & 0xFFFF, (unsigned)(from >> 16), (unsigned)(from & 0xFFFF));
    return 0;
}
