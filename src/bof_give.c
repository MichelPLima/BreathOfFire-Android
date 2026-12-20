/*
 * The game's two common give routines ($94:EAAB adds an item word, $94:EA6C counts one in place) each take
 * one mod_hook, and two features watch them: the playtest progress recorder (observe only) and Archipelago
 * (skips a container's placeholder word). One hook per routine calls both, recorder first.
 */
#include "bof_ap.h"
#include "bof_progress.h"

uint32 BofGiveAdd(CpuState *cpu, uint32 pc24)
{
    BofProgGive(cpu, pc24);
    return BofApGiveSkip(cpu, pc24);
}

uint32 BofGiveCount(CpuState *cpu, uint32 pc24)
{
    BofProgGiveCount(cpu, pc24);
    return BofApGiveSkip(cpu, pc24);
}
