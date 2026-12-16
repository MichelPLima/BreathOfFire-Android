# Native-code report

How much of Breath of Fire runs as native code, and why the rest does not. Measured with
the toolkit's gap bracket (`snesrecomp/docs/GAP_BRACKET.md`) and execution counters
(`snesrecomp/docs/EXECUTION_COUNTERS.md`). The numbers below are the **baseline**, measured
before any compile-list seeding (milestone 4). Milestone 5 works them down and adds a row
to the history table each time.

## Baseline (2026-12-15)

One session: the full milestone-3 route from power-on (`tools/route/lua`, 0a_newgame to
8_menu, ~34,600 frames: name entry, prologue, Sara's scene, chest, town, shrine save,
console reset and reload, world map, a battle, field menu), with Coverage Capture on.

```
floor (compiled):                    18 instruction locations
known gap (code, not native):    26,998   (all executed, never decoded)
native share of known code:       0.07%   (upper bound)
native share of time:             0.03%   (S-CPU cycles)
interpreted cycles:   99.31%  never decoded (missing code)
                       0.58%  wait loop (idle-loop table)
                       0.11%  compiled at this width, not re-entered
                       0.00%  decoded, LLE-only
decode conflicts:         0
RAM routines executed:    0
```

The game is effectively fully interpreted. That is expected at this stage: the scaffold's
compile list (`recomp/bank00.cfg`) holds only the reset and interrupt entry points, so the
analyzer compiles 4 roots (8 variants) and nothing else. It plays correctly that way (the
route passes with 0 dispatch misses), but every routine runs through the interpreter.

## Where the interpreted time goes

**67% is waiting, not work.** The single hottest region is the main-loop task scheduler at
`$80:80AF`–`$80:80D3`. It scans four 16-byte task slots at `$0040` for one that is ready and
rescans until the NMI sets `$0098`. Nothing changes while it spins, so it is a wait loop in
all but name. It is not in the toolkit's idle-loop table, so the bracket counts it as missing
code rather than as a wait. Once compiled it becomes native (and so "native share of time"
will jump), but it still burns host time. It is a candidate for an idle-poll declaration
(`snesrecomp/docs/IDLE_POLL.md`), to be measured in milestone 6.

**The remaining 33% is game work, and it is concentrated:**

| Share of work | Where | What it is (from the code's shape) |
|---:|---|---|
| 50.0% | bank `$84` (126 regions) | Sprite/OAM building for field objects: camera-relative positions (`$0CC6`/`$0CC9`), the sprite table at `$0A80`. Top regions `$84:F45C`, `$84:F0B3`, `$84:F252`, `$84:F1A6`, `$84:F5BC`, `$84:EFBA` |
| 25.7% | bank `$80` (235 regions) | Per-frame field logic (`$80:A945`, checks map `$0C8E` and battle `$0C89`), an animation/sequence reader over a table in bank `$8C` (`$80:C684`), and more |
| 12.0% | bank `$82` (116 regions) | |
| 6.3% | bank `$8B` (111 regions) | Actor update loop with an indirect call per actor, `JSR ($0001,X)` at `$8B:D93F` |
| 6.0% | 9 other banks | |

The top 10 regions are 62% of the work, the top 50 are 90%, the top 100 are 97%. So
compiling a modest set of routines removes nearly all interpreter time on this route.

## Why the rest is not native, and the lever for each

| Cause | Share of interpreted cycles | Lever (milestone 5/6) |
|---|---:|---|
| Never decoded: no compile-list root reaches the code | 99.31% (32% work + 67% scheduler) | Seed the compile list: `static_seed.py`, then `dyn_seed.py` from captures, then `stack_idioms.py --apply` |
| Scheduler idle scan (counted inside "never decoded") | 67% | Compiling it, then an idle-poll declaration (milestone 6) |
| Known wait loop | 0.58% | Idle fast-forward |
| Compiled, not re-entered | 0.11% | Compiled resume; negligible now |

What the seeders are expected to reach:

- **Static seed (ROM only):** a dry run decodes 75,838 instructions, 512 jump tables and
  5,383 entry points. Of the 1,455 routine entries the route actually executed, 1,164 (80%)
  are among them.
- **The other 291 entries** are reached only at run time (indirect calls such as the actor
  dispatcher, computed jumps). `dyn_seed.py` adds them from Coverage Capture files; more
  routes (battles with magic, shops, inns, other towns) will find more.
- **Widths are simple.** Of 2,753 entry observations, 94% run with an 8-bit accumulator and
  16-bit index registers (`M1X0`); only 4 entries ran at two widths. No code runs in
  emulation mode or from RAM. There are no decode conflicts.

## Risks to watch in milestone 5

- **Indirect calls and tables.** The actor dispatcher (`$8B:D93F`) and the 512 jump tables
  are where wrong or missing targets show up. Every change is checked with the oracle and a
  WRAM comparison against the interpreter (`docs/ORACLE.md`, `tools/wram_diff.py`).
- **Coverage is one route.** The known gap only grows with evidence: battles with magic and
  items, shops, inns, the later towns and dungeons will add code. The "native share of known
  code" is an upper bound until more captures stop adding new locations.
- **Frame number on the exit line** counts from the last console reset (the route resets in
  5_reload), so it reads 4,887 although the run was ~34,600 frames. Cycle counters are not
  affected (`EXECUTION_COUNTERS.md`, "Physical work and restored clocks").

## How to reproduce

```sh
bash tools/regen.sh --rom <rom> --native-coverage build/native_coverage.json   # generated code unchanged
SNESRECOMP_TIER2_CAPTURE=1 SNESRECOMP_TIER2_MANIFEST=<capture.json> \
  python tools/route/lua/luaroute.py --exe build-lua/BreathOfFireSNESRecomp.exe --rom <rom> --data <dir> \
  tools/route/lua/0a_newgame.lua tools/route/lua/0b_house.lua tools/route/lua/1_sara.lua ... tools/route/lua/8_menu.lua
python snesrecomp/tools/gap_bracket.py --rom <rom> --coverage build/native_coverage.json \
  --manifest src/gen/program_manifest.json --capture <capture.json> --execution-log <dir>/game.log
python snesrecomp/tools/compile_list/static_seed.py --dry-run . <rom>
```

The run takes about 85 seconds. Capture files and bracket JSON contain ROM addresses only,
but stay out of the repo with the rest of the run output.

## History

| Date | Change | Floor | Known gap | Native share of code | Native share of time |
|---|---|---:|---:|---:|---:|
| 2026-12-15 | Baseline (scaffold compile list) | 18 | 26,998 | 0.07% | 0.03% |
| 2026-12-15 | Static seed (5,381 routines), map-table length fix, region-paced timing + compiled resume | 66,277 | 14,397 | 82.15% | 23.82% |
| 2026-12-15 | Run-based seed (290 call targets from 3 captures: both routes + the first capture) | 73,957 | 11,383 | 86.66% | 24.38% |
| 2026-12-15 | Idle fast-forward on (snesrecomp `2c892318`: scan loops), main-loop task scan skipped | 73,957 | 11,383 | 86.66% | 68.91% |
| 2026-12-15 | Stack-safety pass: 46 routines with stack-dependent control flow kept interpreted | 73,416 | 11,469 | 86.49% | 67.75% |
| 2026-12-15 | snesrecomp `d3affc55`: compiled resume keeps suspended chains compiled (validated here first) | 73,416 | 11,469 | 86.49% | 81.96% |

After the static seed, 96.4% of interpreted cycles are "compiled at this width, not re-entered", 88% of
them the main-loop scheduler at `$80:8065` (entered once from reset, so it never bounces back to
compiled code). Never-decoded code is 2.1%, LLE-only 0.7% (8,035 locations blocked on
`unproven_callee_exit`). Three decode conflicts to check: `$80:814A` in `$00:8148`, `$8B:EB52` in
`$0B:EB50`, `$8B:EC9B` in `$0B:EC99`.

**Equivalence (fixed-input plain route, 47,445 frames, baseline interpreter build vs seeded build):**
WRAM identical at all six checkpoints; across all frames the only differences are `$0081` (the
scheduler's slot counter) and `$1FF3`-`$1FFD` (the NMI's return address on the stack), both inside
the scheduler wait loop. Per-call oracle over the full Lua route: 2,365 calls, 0 failed, 96 unjudged
(interrupt waits). Without region pacing, compiled code charged different cycles than the interpreter
and the timeline shifted 1-2 frames during boot, so fixed inputs landed differently and the RNG
(`$00D1`-`$00D4`, stepped once per game-logic frame by `$80:C9D8`) diverged.

### Run-based seed (2026-12-15)

`dyn_seed.py` added 290 routines that the interpreter called but the static descent never reached (task bodies
the scheduler starts through `JMP ($81FF,X)` or resumes with `RTL` on their own stacks, pointers built at run
time). Executed-but-never-decoded code fell from 2.07% to 0.56% of interpreted cycles. Checks: Lua route from
power-on passes; per-call oracle 2,677 calls, 0 failed, 639 unjudged (all "did not return within four frames":
the new task bodies yield, which the oracle cannot compare); fixed-input route WRAM identical to the
interpreter-only build at all six checkpoints, with the same two idle-loop bytes differing as before.

### Idle fast-forward (2026-12-15)

The main loop's task-slot scan (`$80:80B2`-`$80:80D3`) waits for the NMI to set `$0098`; it was 89% of
interpreted cycles. snesrecomp `2c892318` added scan loops to the idle-loop table (loops whose whole pass ends
in the state it began, here writing only `$0081`), and `GameInitialize` turns the fast-forward on. Native share
of time on the Lua route: 24.4% -> 68.9% (70.1% without interpreted waits); the fixed-input route runs in 63 s
instead of about 100 s. WRAM still matches the interpreter-only build every frame (only the idle-loop counter
and the NMI return address differ, as before) and at all six checkpoints. With it on vs off, all 72 checkpoint
dumps matched except the horizontal beam timestamp on a few APU port reads. The top remaining work gap is
the scheduler itself (19%), then `$84:F0B3` (8%), `$80:8381`, `$8B:D92C`, `$82:9B14`, `$84:F45C` (about 5% each).

### Stack-safety pass (2026-12-15)

`stack_idioms.py --apply` kept 46 routines interpreted, one round (the next found none): 43 under rule B
(a stack-relative store above the routine's own pushes, i.e. it edits a caller's frame or return address) and
9 under rule E (stack switch then pull: the main loop's task switch at `$80:80E9`, which resumes a task on
its own stack). These run correctly on the interpreter but cannot run faithfully compiled. Cost: native share
of time 68.9% -> 67.8%. The main loop's cost now shows as `structural_poison` (18% of interpreted work) instead
of "not re-entered"; it is the same code. Checks: Lua route passes; per-call oracle 2,658 calls, 0 failed,
607 unjudged (all yielding task bodies); fixed-input WRAM identical to the interpreter-only build.

## Sound driver (SPC700 recompiler, milestone 6, 2026-12-15)

The game's sound driver can be compiled too (snesrecomp `docs/SPC_RECOMP.md`). A capture of the fixed-input
route recorded 1,121 executed driver instructions; `tools/spcrecomp/spcrecomp.py` turned them into C. With the
same exe, compiled driver on vs `SNESRECOMP_SPC_RECOMP=0`: WRAM identical every frame and all 72 checkpoint
dumps byte-identical (audio port logs included); 207M SPC instructions ran compiled (1.96M probe fallbacks);
the route took 55 s instead of 59 s.

The generated driver is built from the game's own audio RAM, so it is never committed. To build it locally:

```
cmake -S . -B build-spc -G Ninja -DCMAKE_BUILD_TYPE=Release -DSNESRECOMP_SPC_RECOMP=ON   (plus the usual toolchain flags)
cmake --build build-spc
SNESRECOMP_SPC_CAPTURE=<dir> build-spc/BreathOfFireSNESRecomp.exe ...   (play or run a route that covers the music)
python snesrecomp/tools/spcrecomp/spcrecomp.py <dir>/spccap-*.bin -o build-spc/spcdrv/spc_driver.c
cmake -S . -B build-spc -DSNESRECOMP_SPC_RECOMP_SOURCE=<abs path>/build-spc/spcdrv/spc_driver.c
cmake --build build-spc
```

Code the capture did not reach runs on the interpreter, unchanged. How players get the driver (built by the
launcher from their own ROM) is decided with the launcher, milestone 8.
