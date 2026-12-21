#pragma once
/* Playtest diagnostics (src/bof_playtest.c): off unless diagnostics/on.txt is beside the exe or BOF_DIAG_DIR is set. */
void BofPlaytestInitialize(void);
void BofPlaytestBeforeFrame(void);
void BofPlaytestAfterDraw(void);
/* The MARK key while a panel or the settings menu is open (frozen guest): called on every pump with its name. */
void BofPlaytestPanelPump(const char *panel);
