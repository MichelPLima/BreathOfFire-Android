#ifndef BOF_TTS_H
#define BOF_TTS_H

/* Text-to-speech for dialogue (M21, src/bof_tts.c). Windows SAPI; off by default. */
#include <stdint.h>

#include "mod_hook.h"

#ifdef __cplusplus
extern "C" {
#endif

void BofTtsOnMachineReady(void);
void BofTtsOnShutdown(void);
/* HUD draw form: the caption box for the last complete page (option DIALOGUE CAPTIONS, tts_captions.txt). */
int BofTtsCaptionDraw(uint32_t *px, int stride, int w, int h);

/* mod_hook callbacks declared in recomp/bank80.cfg. */
uint32 BofTtsGlyph(CpuState *cpu, uint32 pc24);
uint32 BofTtsCode(CpuState *cpu, uint32 pc24);

#ifdef __cplusplus
}
#endif

#endif
