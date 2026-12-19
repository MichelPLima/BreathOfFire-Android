#ifndef BOF_TELEPORT_H
#define BOF_TELEPORT_H

#include "mod_hook.h"

/* Test-only door teleport (src/bof_teleport.c); does nothing unless BOF_TP is set. */
void BofTeleportOnMachineReady(void);

/* mod_hook callbacks declared in recomp/bank07.cfg. */
uint32 BofTpMap(CpuState *cpu, uint32 pc24);
uint32 BofTpX(CpuState *cpu, uint32 pc24);
uint32 BofTpY(CpuState *cpu, uint32 pc24);
uint32 BofTpFacing(CpuState *cpu, uint32 pc24);

#endif
