#ifndef BOF_PALPACK_H
#define BOF_PALPACK_H

/* Palette packs (M21, src/bof_palpack.c): human-made palette overrides applied to the picture only. */
#include <stdint.h>

#include "beam_frame_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

void BofPalPackOnMachineReady(void);
void BofPalPackAfterFrame(void);
/* The beam driver's draw (snes_beam_frame_driver_draw_ppu_frame_observed) with the pack's palettes around each line. */
void BofPalPackDraw(SnesBeamRasterObserver *observer, void *context);
int BofPalPackActive(void);
/* FNV-1a 32 over the 16 colours (BGR555, little-endian, bit 15 clear): a pack line's key. */
uint32_t BofPalPackHash(const uint16_t *pal16);

#ifdef __cplusplus
}
#endif

#endif
