#ifndef BOF_ASSIST_H
#define BOF_ASSIST_H

#include "mod_hook.h"

/* Encounters on/off, encounter rate, EXP and gold multipliers (src/bof_assist.c). */
void BofAssistOnMachineReady(void);
/* Nonzero while an EXP or gold multiplier is on (lifetime stats mark those battles). */
int BofAssistRewardsMultiplied(void);
uint32 BofEncounterCheck(CpuState *cpu, uint32 pc24);
uint32 BofEncounterRoll(CpuState *cpu, uint32 pc24);
uint32 BofGoldReward(CpuState *cpu, uint32 pc24);
uint32 BofExpReward(CpuState *cpu, uint32 pc24);

#endif
