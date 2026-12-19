#ifndef BOF_GAMEDATA_H
#define BOF_GAMEDATA_H

#include "mod_hook.h"

/* Full bag, Nina's EXP curve, the damage overflow fix and the test-only chapter start (src/bof_gamedata.c). */
void BofGameDataOnMachineReady(void);
uint32 BofFullBag(CpuState *cpu, uint32 pc24);
uint32 BofNinaExp(CpuState *cpu, uint32 pc24);
uint32 BofDamageDivide(CpuState *cpu, uint32 pc24);
uint32 BofDebugStart(CpuState *cpu, uint32 pc24);

#endif
