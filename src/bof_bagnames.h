#pragma once
#include <stdint.h>
/* HUD element: full item names in counted list cells (src/bof_bagnames.c). pillar: field x 0 on the canvas / 2. */
int BofBagNamesDraw(uint32_t *px, int stride, int w, int h, int pillar);
/* With the Definitive names on: the full name of the stackable item a counted cell shows cut to six letters, given
 * the cell's six (top, bottom) BG tile pairs; its character codes (0-terminated) in out, and its length. 0 when the
 * names are off, or no single item matches (src/bof_gbaui.c redraws battle lists in the GBA style with it). */
int BofBagNamesFullName(const uint16_t top[6], const uint16_t bot[6], uint8_t out[9]);
