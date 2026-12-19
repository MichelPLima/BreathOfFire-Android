#ifndef BOF_FFAUDIO_H
#define BOF_FFAUDIO_H

#include "mod_hook.h"

/* Fast-forward sound (src/bof_ffaudio.c): music at normal tempo while Turbo is held, the original sped-up
 * sound, or silence; and the fast-forward speed row. */
void BofFfAudioOnMachineReady(void);
void BofFfAudioTurboChanged(int on);
void BofFfAudioAfterFrame(void);
void BofFfAudioOnShutdown(void);

/* From BofMusicCommand ($00:8494): the command the NMI is handing the sound chip, with the $F6 fade rate. */
void BofFfAudioCommand(unsigned cmd, unsigned rate);

/* mod_hook callback declared in recomp/bank0a.cfg: an upload to the sound chip has finished. */
uint32 BofFfUploadDone(CpuState *cpu, uint32 pc24);

#endif
