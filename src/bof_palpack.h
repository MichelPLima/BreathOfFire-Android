#ifndef BOF_PALPACK_H
#define BOF_PALPACK_H

/* Palette packs (M21, src/bof_palpack.c): human-made palette overrides applied to the picture only. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void BofPalPackOnMachineReady(void);
void BofPalPackAfterFrame(void);
/* FNV-1a 32 over the 16 colours (BGR555, little-endian, bit 15 clear): a pack line's key. */
uint32_t BofPalPackHash(const uint16_t *pal16);

#ifdef __cplusplus
}
#endif

#endif
