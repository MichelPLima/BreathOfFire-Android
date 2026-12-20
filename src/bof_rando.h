#ifndef BOF_RANDO_H
#define BOF_RANDO_H

#include "mod_hook.h"

/* Seeded randomizer v1, "safe shuffle" (src/bof_rando.c, generator in src/bof_rando_gen.c). */

/* From the title's initialization, after BofLangApply and before the reset: reads randomizer.ini, generates
 * (or reloads) the placement and arms the hooks and operands that give it. */
void BofRandoApply(void);
/* After the machine exists: the seed's own save folder, seed.json and spoiler, achievements off, menu rows. */
void BofRandoOnMachineReady(void);
/* Test only (BOF_RANDO_PROBE=1): logs inventory and collected-flag changes to stderr. */
void BofRandoBeforeFrame(void);

/* mod_hooks in recomp/bank07.cfg */
uint32 BofRandoChestItem(CpuState *cpu, uint32 pc24);
uint32 BofRandoHiddenItem(CpuState *cpu, uint32 pc24);
uint32 BofRandoShopId(CpuState *cpu, uint32 pc24);
/* The id a shop sells in a row this run (the shuffled one when shop stock is on). Returns 0 when the randomizer
 * does not change shops, and the caller reads the ROM as usual. */
int BofRandoShopRow(int shop, int row, uint8_t *id);

#endif
