#ifndef BOF_DEFX_H
#define BOF_DEFX_H

#include <stdint.h>

#include "mod_hook.h"

/* Gameplay switches (src/bof_defx.c): shared EXP, uncapped damage and ATK/DEF, party rotate. All default to the
 * original game. */
void BofDefxOnMachineReady(void);
/* Nonzero while the Definitive item/enemy names are in the ROM image. */
int BofDefxNamesOn(void);
uint32 BofDefxExpCount(CpuState *cpu, uint32 pc24);
uint32 BofDefxExpLoop(CpuState *cpu, uint32 pc24);
uint32 BofDefxExpReserve(CpuState *cpu, uint32 pc24);
uint32 BofDefxExpPool(CpuState *cpu, uint32 pc24);
uint32 BofDefxExpPoolEnd(CpuState *cpu, uint32 pc24);
uint32 BofDefxAtkRatio(CpuState *cpu, uint32 pc24);
uint32 BofDefxEquipCap(CpuState *cpu, uint32 pc24);
uint32 BofDefxDamageDigits(CpuState *cpu, uint32 pc24);
uint32 BofDefxRotate(CpuState *cpu, uint32 pc24);
uint32 BofDefxHitProbe(CpuState *cpu, uint32 pc24);
uint32 BofDefxDamageProbe(CpuState *cpu, uint32 pc24);

#endif
