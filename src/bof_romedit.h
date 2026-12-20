#ifndef BOF_ROMEDIT_H
#define BOF_ROMEDIT_H

/* The Definitive data that lives in the cartridge image (src/bof_romedit.c): the Definitive names
 * (src/bof_defx.c), the Definitive balance tables and gear names (src/bof_debalance.c) and the Karn fusion order
 * (src/bof_definitive.c). Each switch only asks; the bytes go in through the engine's guarded image edit
 * (snesrecomp/runner/src/program_sources.h) at a quiescent guest boundary, so native code is reselected against the
 * image it actually runs on. */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Once the machine is ready, before the first frame (main.c, after the switches have read their files). */
void BofRomEditApplyNow(void);
/* After a switch changes: the image follows at the next frame boundary. */
void BofRomEditRequest(void);
/* Each frame boundary, before the frame runs (game_rtl.c). */
void BofRomEditBeforeFrame(void);

/* The writers, called with the edit's private copy of the image: each writes the bytes its switch wants now (the
 * original bytes when off), so applying twice changes nothing. */
void BofDefxFillNames(uint8_t *image, size_t size);
void BofDeBalanceFillImage(uint8_t *image, size_t size);
void BofDefinitiveFillFusion(uint8_t *image, size_t size);
/* 1 when a gear name the balance wants was put back to the original by someone else (Archipelago). */
int BofDeBalanceImageStale(const uint8_t *image, size_t size);

#ifdef __cplusplus
}
#endif

#endif
