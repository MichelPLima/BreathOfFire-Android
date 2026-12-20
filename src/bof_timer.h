#ifndef BOF_TIMER_H
#define BOF_TIMER_H

/* Speedrun timer core (M10, src/bof_timer.c): real time, game time, splits, golds and PB, kept in files.
 * The on-screen box is BofTimerHudDraw, drawn by src/bof_hud.c. */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum BofTimerState { kBofTimer_Off, kBofTimer_Waiting, kBofTimer_Running, kBofTimer_Finished } BofTimerState;

BofTimerState BofTimerGetState(void);
uint32_t BofTimerGameFrames(void);        /* IGT: emulated frames since the start (/ 60.0988 for seconds) */
double BofTimerRealSeconds(void);         /* RTA: wall clock since the start */
int BofTimerPractice(void);               /* a save state, rewind or reset happened during the run */
int BofTimerSplitCount(void);
const char *BofTimerSplitName(int i);
/* Frames of game time at which split i was reached, or 0 if not yet. */
uint32_t BofTimerSplitFrames(int i);
/* "1:02:13.45" */
void BofTimerFormat(double seconds, char *out, size_t cap);

/* HUD draw form: the timer box in its corner of the canvas (w x h, twice the field). */
int BofTimerHudDraw(uint32_t *px, int stride, int w, int h);

void BofTimerOnMachineReady(void);
void BofTimerAfterFrame(void);
void BofTimerOnShutdown(void);

#ifdef __cplusplus
}
#endif

#endif
