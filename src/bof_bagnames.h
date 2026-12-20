#pragma once
#include <stdint.h>
/* HUD element: full item names in counted list cells (src/bof_bagnames.c). pillar: field x 0 on the canvas / 2. */
int BofBagNamesDraw(uint32_t *px, int stride, int w, int h, int pillar);
