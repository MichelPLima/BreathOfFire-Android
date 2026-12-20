/* Hold to run (quality of life): hold B while walking to move at twice the speed, like the GBA release.
 *
 * Every step starts in $87:9F4B: the target is the next tile (16 px, table $81:FB2B) and the velocity comes
 * from $81:FB3B (1 px a frame). The routine already has a double-speed path, $87:9FF4, which the developers
 * used for a debug fast walk ($7E:FFFA & $82 == $82, hero only); the mover ($87:A04B) clamps at the target
 * tile, so 2 px a frame lands on the same tile edges. This option takes that same path, and only when:
 *   - the step was started by the D-pad ($87:9E1B, the caller that reads $0CAB & $0F), never by an event
 *     script, so scripted movement keeps its timing;
 *   - the object is the hero ($83 == 0), and B is held ($0CAB & $80, the pad byte the D-pad comes from).
 * Party followers ($87:AFD0, follower step start) copy the leader's ($1000) speed: $1081 bit 7, or the same
 * debug check, doubles their velocity at $87:B018. A follower's step goes from where it stands to where the
 * leader started its last step ($107C/$107E), so a follower left at 1 px a frame falls a tile further behind
 * every step and then cuts straight across to the leader's stale position, through walls. The follower hook
 * at $87:B009 doubles the follower whenever the leader's current step is a run step (its velocity is 2 px a
 * frame on an axis and $1081 has no speed bits, which only this option produces), so the chain stays in
 * lockstep exactly as at walking speed.
 * It also fixes the late A button after a sprint: the hero's talk/open request waits until the follower
 * chain has finished its steps, which a lagging follower dragged out by seconds.
 * The choice is kept in run.txt beside the executable and applies at once. mod_hooks in recomp/bank07.cfg. */
#include "bof_run.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_rtl.h"
#include "host_paths.h"
#include "snes_settings_menu.h"
#include "bof_stats.h"

enum { kOff, kHoldB, kModes };
enum { kPadStepHook = 0x879E1Bu, kSpeedHook = 0x879FE4u, kFollowerHook = 0x87B009u };

static const char *const kNames[kModes] = { "off", "hold_b" };
static const char *const kChoices[kModes] = { "OFF", "HOLD B" };
static int s_mode;
static int s_pad_step;   /* the step being started came from the D-pad */

static int read_mode(void)
{
    char path[1024], buf[32] = "";
    if (!snesrecomp_exe_dir_path("run.txt", path, sizeof path)) return kOff;
    FILE *f = fopen(path, "rb");
    if (!f) return kOff;
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    for (int i = 0; i < kModes; i++)
        if (!strncmp(buf, kNames[i], strlen(kNames[i]))) return i;
    return kOff;
}

static int run_get(void *ud) { (void)ud; return s_mode; }
static void run_set(void *ud, int value)
{
    (void)ud;
    if (value < 0 || value >= kModes) return;
    s_mode = value;
    char path[1024];
    if (!snesrecomp_exe_dir_path("run.txt", path, sizeof path)) return;
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "[run] cannot write %s\n", path); return; }
    fprintf(f, "%s\n", kNames[value]);
    fclose(f);
}

uint32 BofRunPadStep(CpuState *cpu, uint32 pc24)
{
    (void)cpu; (void)pc24;
    s_pad_step = 1;
    BofStatsOnPadStep();   /* lifetime stats: this PC is a D-pad step start */
    return 0;
}

uint32 BofRunSpeed(CpuState *cpu, uint32 pc24)
{
    const int pad = s_pad_step;
    s_pad_step = 0;
    if (s_mode != kHoldB || !pad) return 0;
    if (g_ram[(cpu->D + 0x83) & 0xFFFF] != 0) return 0;   /* hero only */
    static int test_held = -1;   /* BOF_RUN_TEST_HELD: headless tests count B as held */
    if (test_held < 0) test_held = getenv("BOF_RUN_TEST_HELD") != NULL;
    if (!test_held && !(g_ram[0x0CAB] & 0x80)) return 0;  /* B held */
    return (pc24 & 0xFF0000u) | 0x9FF4u;
}

/* $87:B009, follower step start, reached only when the leader's $81 has none of the speed bits. */
uint32 BofRunFollower(CpuState *cpu, uint32 pc24)
{
    (void)cpu;
    if (s_mode != kHoldB) return 0;
    const uint16 vx = (uint16)(g_ram[0x1024] | g_ram[0x1025] << 8);   /* leader velocity, 8.8 */
    const uint16 vy = (uint16)(g_ram[0x1029] | g_ram[0x102A] << 8);
    if (vx != 0x0200 && vx != 0xFE00 && vy != 0x0200 && vy != 0xFE00) return 0;
    return (pc24 & 0xFF0000u) | 0xB018u;
}

void BofRunOnMachineReady(void)
{
    const char *env = getenv("BOF_RUN");   /* test override: off / hold_b */
    s_mode = read_mode();
    if (env) for (int i = 0; i < kModes; i++) if (!strcmp(env, kNames[i])) s_mode = i;
    if (!snes_mod_hook_arm(kPadStepHook, true) || !snes_mod_hook_arm(kSpeedHook, true)
        || !snes_mod_hook_arm(kFollowerHook, true))
        fprintf(stderr, "[run] no mod_hook at $879E1B/$879FE4/$87B009 in this build; hold to run is unavailable\n");
    SnesSettingItem it;
    memset(&it, 0, sizeof it);
    it.kind = kSnesSetting_Choice;
    it.label = "RUN";
    it.choices = kChoices;
    it.count = kModes;
    it.get = run_get;
    it.set = run_set;
    it.help = "Hold B: walk at twice the speed while B is held, like the GBA version. Events keep their own pace.";
    snes_settings_menu_add(&it);
}
