#ifndef BOF_WIDESCREEN_H
#define BOF_WIDESCREEN_H

/* Widescreen field and world map (src/bof_widescreen.c). */
struct SnesWidescreenMod;

void BofWidePrepareFrame(int drawable_w, int drawable_h, int *frame_w, int *frame_h);
const struct SnesWidescreenMod *BofWideMod(void);
void BofWideAfterConfig(void);
void BofWideDrawPpuFrame(void);
void BofWideOnMachineReady(void);   /* battle sides option */
/* The last drawn field was a battle picture (smooth motion leaves battles alone). */
int BofWideInBattle(void);

#endif
