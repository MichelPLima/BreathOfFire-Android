#ifndef BOF_FLASH_H
#define BOF_FLASH_H

/* Reduce flashing (accessibility), src/bof_flash.c. */
void BofFlashOnMachineReady(void);

/* After a picture is drawn: the display brightness (0-15) it should be shown at, 15 = as drawn. When it is below 15
 * the caller draws the picture again with BofFlashDim set. */
int BofFlashMeasure(void);

/* While a dimmed picture is drawn: the brightness each line's own is scaled by (15 = none). */
extern int g_bof_flash_dim;

#endif
