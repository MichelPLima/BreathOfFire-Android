#ifndef BOF_RUN_H
#define BOF_RUN_H

#include "mod_hook.h"

/* Hold to run (src/bof_run.c). */
void BofRunOnMachineReady(void);

/* mod_hook callbacks declared in recomp/bank87.cfg. */
uint32 BofRunPadStep(CpuState *cpu, uint32 pc24);
uint32 BofRunSpeed(CpuState *cpu, uint32 pc24);
uint32 BofRunFollower(CpuState *cpu, uint32 pc24);

#endif
