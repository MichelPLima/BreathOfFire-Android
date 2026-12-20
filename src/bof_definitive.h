#ifndef BOF_DEFINITIVE_H
#define BOF_DEFINITIVE_H

#include <stdint.h>

#include "mod_hook.h"

/* Definitive Edition gameplay switches (src/bof_definitive.c): field changes, Karn's fusion order, continuing after
 * the ending. All default to the original game. */
void BofDefinitiveOnMachineReady(void);
int BofDeFieldOn(void);    /* Definitive field changes: Prima is warp slot 15 */
int BofDeFusionOn(void);   /* Karn fusion order: Definitive */
int BofDeBalanceOn(void);  /* Definitive balance (src/bof_debalance.c) */
uint32 BofDeWarpVisit(CpuState *cpu, uint32 pc24);
uint32 BofDeWarpVisitPrima(CpuState *cpu, uint32 pc24);
uint32 BofDeWarpName(CpuState *cpu, uint32 pc24);
uint32 BofDeWarpMap(CpuState *cpu, uint32 pc24);
uint32 BofDeWarpXY(CpuState *cpu, uint32 pc24);
uint32 BofDeWarpCast(CpuState *cpu, uint32 pc24);
uint32 BofDeWoods(CpuState *cpu, uint32 pc24);
uint32 BofDeRipple(CpuState *cpu, uint32 pc24);
uint32 BofDeFlagSet(CpuState *cpu, uint32 pc24);
uint32 BofDeFusionNeeds(CpuState *cpu, uint32 pc24);
uint32 BofDeEndingWarp(CpuState *cpu, uint32 pc24);
uint32 BofDeObjectProbe(CpuState *cpu, uint32 pc24);
uint32 BofDeBFlagProbe(CpuState *cpu, uint32 pc24);

#endif
