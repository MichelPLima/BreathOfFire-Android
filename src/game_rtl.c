/*
 * Breath of Fire — per-game runtime glue.
 *
 * THIS FILE IS THE PORT. Everything else the scaffold produced is layout,
 * build wiring, and packaging; this is where the actual work happens.
 *
 * The framework does not, and cannot, drive an arbitrary SNES game on its
 * own. Two responsibilities always land on the game host:
 *
 *   1. Deciding what "one frame" means for THIS title, and returning from
 *      run_frame() at that boundary. A real ROM's reset vector never
 *      returns — it enters a main loop that waits on vblank — so somebody
 *      has to choose the yield point.
 *   2. Delivering NMI/IRQ at the hardware edge (see
 *      snesrecomp/docs/FRAME_MODEL_HOSTS.md).
 *
 * A new port starts on the framework's beam-aligned driver
 * (runner/src/beam_frame_driver.h): one frame is one PPU field, cut at the
 * beam's vblank edge; interrupts -- raster splits and a coprocessor's IRQ
 * line -- are taken where the beam latches them; parked time still runs the
 * beam, APU and coprocessors; and the field is rasterized from the raster
 * journal with real HDMA. It is the framework's, so a fix to it reaches this
 * port on a submodule pull.
 *
 * This file used to hold its own copy of a simpler driver: frames measured
 * from wherever the CPU last stopped, NMI delivered at an arbitrary beam
 * position, the field drawn with end-of-frame register state. A game that
 * uploads in vblank between INIDISP=$80 and $0F flickered black, and one
 * that chains raster splits fell apart. Replace these calls only for what
 * the driver does not do; MetalWarriorsSNESRecomp's src/mw_rtl.c and
 * GundamWingEndlessDuelSNESRecomp's src/game_rtl.c are developed examples of
 * title-specific drivers.
 */

#include "game_rtl.h"

#include "beam_frame_driver.h"
#include "common_rtl.h"
#include "snes/interp_bridge.h"
#include "bof_lang.h"
#include "bof_playtest.h"
#include "bof_rando.h"
#include "bof_ap.h"
#include "bof_widescreen.h"
#include "bof_wave.h"
#include "bof_fieldguide.h"

void GameRunOneFrame(void)
{
    /* Run-ahead's speculative frames are rewound afterwards, but C state is not: the playtest recorder logs real
     * frames only. */
    if (!RtlSpeculativeFrame()) { BofPlaytestBeforeFrame(); BofRandoBeforeFrame(); BofApBeforeFrame(); }
    BofWaveBeforeFrame();   /* reads WRAM only: the camera the frame's picture shows (src/bof_wave.c) */
    snes_beam_frame_driver_run_frame();
}

void GameDrawPpuFrame(void)
{
    BofWideDrawPpuFrame();
    BofPlaytestAfterDraw();
}

/* The master-clock timeline (docs/FRAME_MODEL_HOSTS.md, "Hardware timing rules"): the SPC on the CPU's master
 * clock, and the beam and the driver on MesenCE's rules -- DRAM refresh at its place on every line, the 60-clock
 * interrupt sequence and the field NMI's instruction boundary, $4212 at the read's own clock, the short line, the
 * reset clock. Without it refresh is charged by elapsed CPU time (one stall per 1,404 clocks rather than per line)
 * and interrupts enter in no time, and the game runs ahead of the beam. Set before snes_reset. */
static void GameInitialize(void)
{
    RtlApuUseMasterClock(true, 0);
    /* Wait loops the recompiler found in the ROM (g_idle_loops) are charged whole iterations up to the next event
     * instead of being interpreted (docs/IDLE_POLL.md). The big one is the main loop's task-slot scan at
     * $80:80B2-$80:80D3, which waits for the NMI to set $0098 and was 89% of interpreted cycles: on the fixed-input
     * route it raised the native share of time from 22% to 68% with WRAM identical every frame.
     * SNESRECOMP_IDLE_FF=0 turns it off. */
    interp_bridge_set_idle_ff(true);
    /* The main loop's wait, for Native Pace (snesrecomp docs/NATIVE_PACE.md): the task-slot scan at
     * $80:80AF-$80:80D3 spins until the NMI sets $0098 or a task becomes runnable. It writes its slot counter
     * $0081 every pass, so the driver's quiescent-poll test cannot see it as a wait; declare the range. The
     * paths that resume or start a task ($80:80D6, $80:80F3) are outside it and stay counted as work. */
    snes_beam_frame_driver_set_native_pace_wait_pc(0x8080AFu, 0x8080D3u);
    /* The player's language (src/bof_lang.c), installed before the reset so no guest code sees English first. */
    BofLangApply();
    /* The randomizer (src/bof_rando.c) after the language, so it reads the tables the player will play. */
    BofRandoApply();
    BofApApply();
    BofPlaytestInitialize();
}

void GameSessionReset(void)
{
    /* Rematch / soft-return: clear anything that must not survive a new
     * session. recomp-ai-rules/NETPLAY.md §3 — sticky state that "has always
     * been fine" is the usual desync culprit, because single-player never
     * re-enters the boot path twice in one process. */
    snes_beam_frame_driver_reset();
}

/* The Archipelago chunk (src/bof_ap.c) follows the Field Guide's: the preflight checks the rest without it. */
static bool FgPreflight(const void *data, size_t size)
{
    return BofFieldGuideStatePreflight(data, size - BofApStateTail(data, size)) != 0;
}
static void StateSaveExtra(struct SaveLoadInfo *sli) { BofFieldGuideStateSave(sli); BofApStateSave(sli); }
static void StateLoadExtra(struct SaveLoadInfo *sli, uint32_t version) { BofFieldGuideStateLoad(sli, version); BofApStateLoad(sli); }

const RtlGameInfo kGameInfo = {
    .title = "breathoffire",
    .initialize = &GameInitialize,
    .run_frame = &GameRunOneFrame,
    .draw_ppu_frame = &GameDrawPpuFrame,
    .save_name_prefix = "save",
    .session_reset = &GameSessionReset,
    .hardware_reset = &GameSessionReset,
    /* The beam driver's chunk, then the Field Guide's map (src/bof_fieldguide.c). */
    .state_save_extra = &StateSaveExtra,     /* then the Archipelago received-item index */
    .state_load_extra = &StateLoadExtra,
    .on_state_loaded = &snes_beam_frame_driver_state_loaded,
    .snapshot_guard_identity = &snes_beam_frame_driver_state_identity,
    .snapshot_preflight = &FgPreflight,
};
