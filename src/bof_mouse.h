#ifndef BOF_MOUSE_H
#define BOF_MOUSE_H

/* Mouse in the game's own menus (M17, src/bof_mouse.c). Off by default. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

union SDL_Event;

void BofMouseOnMachineReady(void);
/* SnesDesktopHostGame.handle_event: notes pointer motion, buttons and the wheel; never consumes an event. */
int BofMouseHandleEvent(const union SDL_Event *event);
/* SnesDesktopHostGame.title_inputs: the d-pad steps, A and B the mouse asks for, in the runner_input.h layout. */
uint32_t BofMouseTitleInputs(uint32_t human);

#ifdef __cplusplus
}
#endif

#endif
