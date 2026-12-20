#ifndef BOF_AP_H
#define BOF_AP_H

/* Archipelago multiworld client, game side (src/bof_ap.c; the network side is src/bof_ap_net.c).
 * docs/ARCHIPELAGO.md describes it for players and testers. */
#include <stddef.h>
#include <stdint.h>
#include "mod_hook.h"

#ifdef __cplusplus
extern "C" {
#endif

struct SaveLoadInfo;

/* archipelago.ini [Archipelago] Enabled (or BOF_AP=on): read once. The randomizer's own placement stays off. */
int BofApEnabled(void);
/* After the ROM is loaded, before the machine (game_rtl.c), and once the machine is ready (main.c). */
void BofApApply(void);
void BofApOnMachineReady(void);
/* Each real (non-speculative) frame: location checks, item delivery, the goal. */
void BofApBeforeFrame(void);
void BofApOnShutdown(void);

/* For the chest / hidden-spot hooks in src/bof_rando.c: 1 and the word the container shows when Archipelago owns
 * this location (the item is then given by the server, not by the container). chest_x = the record's offset
 * from $8A:A000 (X at $87:940F), hidden_flag = $04 at $87:A2B1. */
int BofApChestWord(unsigned chest_x, uint16_t *word);
int BofApHiddenWord(unsigned hidden_flag, uint16_t *word);

/* mod_hooks at the entries of the give routines $94:EAAB and $94:EA6C: an Archipelago placeholder (quantity 0)
 * is not added to the bag; the routine returns "given" from its own CLC; RTL. */
uint32 BofApGiveSkip(CpuState *cpu, uint32 pc24);

/* Save-state chunk (game_rtl.c chains it after the Field Guide's): the received-item index rides with a state. */
void BofApStateSave(struct SaveLoadInfo *sli);
void BofApStateLoad(struct SaveLoadInfo *sli);
/* Size of the chunk at the end of a state blob (0 = none), for the snapshot preflight. */
size_t BofApStateTail(const void *data, size_t size);

#ifdef __cplusplus
}
#endif

#endif
