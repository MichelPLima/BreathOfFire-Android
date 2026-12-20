#ifndef BOF_MOTION_H
#define BOF_MOTION_H

/* Smooth motion: pictures between frames on screens faster than 60 Hz (src/bof_motion.c). */
#include <stddef.h>
#include <stdint.h>

#include "mod_hook.h"

struct SnesMotionRecord;

/* Title data per record (the motion record's game block). */
#define BOF_MOTION_GAME_BYTES 1024

void BofMotionOnMachineReady(void);   /* the SMOOTH MOTION option */
void BofMotionOnShutdown(void);

/* SnesDesktopHostGame hooks. */
int BofMotionRecord(void);
void BofMotionCapture(struct SnesMotionRecord *record);
double BofMotionPresentationHz(double display_refresh);
int BofMotionPresentationVsync(void);
int BofMotionPresentScale(int frame_w, int frame_h);
int BofMotionDrawFrameScaled(uint8_t *dst, size_t pitch, const uint8_t *field, int frame_w, int frame_h,
                             int scale, double alpha);

/* Observation hooks on the sprite builder (recomp/bank04.cfg); they only read. */
uint32 BofMotionBuildBegin(CpuState *cpu, uint32 pc24);
uint32 BofMotionEmit(CpuState *cpu, uint32 pc24);
uint32 BofMotionBuildEnd(CpuState *cpu, uint32 pc24);

/* Widescreen's sprite sides: keep the builds while side areas can show, and give each OAM slot of `oam`
 * (the PPU's low table) the screen x of the object that drew it. 0: no build matches (owned all 0). */
void BofMotionKeepBuilds(int on);
int BofMotionSlotAnchors(const uint16_t *oam, int16_t ax[128], uint8_t owned[128]);

#endif
