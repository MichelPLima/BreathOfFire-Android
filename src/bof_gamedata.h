#ifndef BOF_GAMEDATA_H
#define BOF_GAMEDATA_H

#include "mod_hook.h"

/* Full bag, storage slot 127 fix, Nina's EXP curve and the test-only chapter start (src/bof_gamedata.c). */
void BofGameDataOnMachineReady(void);
uint32 BofFullBag(CpuState *cpu, uint32 pc24);
uint32 BofStorageSlots(CpuState *cpu, uint32 pc24);
uint32 BofNinaExp(CpuState *cpu, uint32 pc24);
uint32 BofDebugStart(CpuState *cpu, uint32 pc24);

#endif
