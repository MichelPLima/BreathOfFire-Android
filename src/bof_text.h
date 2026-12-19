#ifndef BOF_TEXT_H
#define BOF_TEXT_H

#include "mod_hook.h"

/* Text speed option (src/bof_text.c). */
void BofTextOnMachineReady(void);

/* mod_hook callback declared in recomp/bank80.cfg. */
uint32 BofTextGlyph(CpuState *cpu, uint32 pc24);

#endif
