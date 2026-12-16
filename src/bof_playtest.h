#pragma once
/* Playtest diagnostics (src/bof_playtest.c): off unless diagnostics/on.txt is beside the exe or BOF_DIAG_DIR is set. */
void BofPlaytestInitialize(void);
void BofPlaytestBeforeFrame(void);
void BofPlaytestAfterDraw(void);
