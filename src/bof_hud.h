#ifndef BOF_HUD_H
#define BOF_HUD_H

/* The HUD layer for Breath of Fire (src/bof_hud.c): menu notes, enemy HP, speedrun timer, captions; test shots. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void BofHudOnMachineReady(void);
/* SnesDesktopHostGame.end_sim_frame: writes the test shots BOF_HUD_SHOT asks for. */
void BofHudEndSimFrame(const uint8_t *field, unsigned number);
/* Nonzero while the picture is lit (no forced blank, full brightness): HUD elements hide otherwise. */
int BofHudPictureVisible(void);

#ifdef __cplusplus
}
#endif

#endif
