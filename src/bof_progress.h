#pragma once
/* Progress recorder (src/bof_progress.c), part of the playtest diagnostics: on whenever they are. */
#include <stdint.h>

#include "mod_hook.h"

void BofProgressOpen(const char *dir, long long session);   /* from BofPlaytestInitialize */
void BofProgressOnMachineReady(void);
void BofProgressFrame(void);   /* real frames only, before the frame runs */
void BofProgressFlush(void);
void BofProgressFormation(unsigned formation);   /* from BofTestFormation ($94:F2FC, A = formation) */

uint32 BofProgGive(CpuState *cpu, uint32 pc24);
uint32 BofProgGiveCount(CpuState *cpu, uint32 pc24);
uint32 BofProgGold(CpuState *cpu, uint32 pc24);
uint32 BofProgShopBuy(CpuState *cpu, uint32 pc24);
uint32 BofProgPartyOp(CpuState *cpu, uint32 pc24);
uint32 BofProgScriptFlag(CpuState *cpu, uint32 pc24);
uint32 BofProgMessage(CpuState *cpu, uint32 pc24);
