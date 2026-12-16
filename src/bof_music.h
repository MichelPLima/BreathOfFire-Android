#ifndef BOF_MUSIC_H
#define BOF_MUSIC_H

#include "mod_hook.h"

/* Music packs: MSU-1 tracks in place of the sound chip's songs (src/bof_music.c, docs/MUSIC.md). */
void BofMusicOnMachineReady(void);
const char *BofMusicStatus(void);

/* mod_hook callbacks declared in recomp/bank00.cfg and bank0a.cfg. */
uint32 BofMusicStart(CpuState *cpu, uint32 pc24);
uint32 BofMusicCommand(CpuState *cpu, uint32 pc24);
uint32 BofMusicTick(CpuState *cpu, uint32 pc24);

#endif
