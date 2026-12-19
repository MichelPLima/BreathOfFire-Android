/* Test-only door teleport: BOF_TP=MAP,X,Y[,FACING] (hex map, decimal x/y in
 * map pixels, facing 0-3) sends the next door the hero walks through to that
 * map and spot instead of its own destination, once. Headless tests use it
 * to reach dungeons and their battles from any save state; nothing else does,
 * and without BOF_TP the hooks are never armed.
 *
 * The door code ($87:ABE2) finds the door record in bank $A7 (11 bytes: step
 * x, step y, destination x, y, map, facing) and stores each field from it:
 * map at $87:AC2F, x at $AC44 (| 8), y at $AC54 (| $C), facing at $AC62.
 * Each hook swaps the value in A just before its store. */
#include "bof_teleport.h"

#include <stdio.h>
#include <stdlib.h>

static int s_on, s_map, s_x, s_y, s_facing;

static void Disarm(void)
{
    snes_mod_hook_arm(0x87AC2Fu, false);
    snes_mod_hook_arm(0x87AC44u, false);
    snes_mod_hook_arm(0x87AC54u, false);
    snes_mod_hook_arm(0x87AC62u, false);
}

void BofTeleportOnMachineReady(void)
{
    const char *e = getenv("BOF_TP");
    if (!e || !*e) return;
    s_facing = 0;
    if (sscanf(e, "%x,%d,%d,%d", &s_map, &s_x, &s_y, &s_facing) < 3) {
        fprintf(stderr, "[bof_tp] BOF_TP wants MAP,X,Y[,FACING]\n");
        return;
    }
    s_on = 1;
    snes_mod_hook_arm(0x87AC2Fu, true);
    snes_mod_hook_arm(0x87AC44u, true);
    snes_mod_hook_arm(0x87AC54u, true);
    snes_mod_hook_arm(0x87AC62u, true);
    fprintf(stderr, "[bof_tp] next door goes to map %X at %d,%d\n", s_map, s_x, s_y);
}

uint32 BofTpMap(CpuState *cpu, uint32 pc24)    { (void)pc24; if (s_on) cpu->A = (uint16)(s_map & 0x7FFF); return 0; }
uint32 BofTpX(CpuState *cpu, uint32 pc24)      { (void)pc24; if (s_on) cpu->A = (uint16)((s_x & 0x7FF0) | 8); return 0; }
uint32 BofTpY(CpuState *cpu, uint32 pc24)      { (void)pc24; if (s_on) cpu->A = (uint16)((s_y & 0xFFF0) | 0xC); return 0; }
uint32 BofTpFacing(CpuState *cpu, uint32 pc24)
{
    (void)pc24;
    if (!s_on) return 0;
    cpu->A = (uint16)((cpu->A & 0xFF00) | (s_facing & 3));
    s_on = 0;
    Disarm();
    fprintf(stderr, "[bof_tp] teleported\n");
    return 0;
}
