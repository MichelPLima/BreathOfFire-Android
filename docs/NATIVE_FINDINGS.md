# Native-code findings

One line per finding from closing native gaps (milestone 5 onward): where, verdict, cause, and what was
done. `docs/NATIVE_CODE.md` has the measurements; this is the running list behind them.

| Date | PC | Verdict | Cause | Action |
|---|---|---|---|---|
| 2026-12-15 | `$8A:C409` (in `$8A:C400`, per-map event dispatcher, `JSR ($C410,X)` on map id `$0C8E`) | Game config + engine bug | Static seed recovered 256 of the table's 496 entries. Maps `>= $100` took the out-of-range path, which runs the live pointer interpreted but **drops its return status** (`(void)interp_tier_run_call_frame`), so a handler that waits for a frame was treated as returned: the stone scene on map `$1BE` hung (cutscene mode, no box). Found by deny-gate bisection (7,979 routines, 6 rounds); the per-call oracle passed its first 4 calls, which were in-range | `indirect_dispatch c409 496 idx:X tables:c410` in `recomp/bank0a.cfg`. Engine issue (status dropped on the out-of-range path; the pointer-switch default skips the call silently) reported to the snesrecomp session |
| 2026-12-15 | whole program (timing) | Project config | Compiled blocks charged cycles in aggregate, unlike the interpreter: oracle frame 124 ends at `$80:CAD9` 10 cycles late vs `$80:CAEC`; boot shifted 1-2 frames, fixed-input runs then diverged (RNG `$00D1`-`$00D4`) | `instruction_blocks`, `region_paced`, `aot_resume` in `recomp/generate.toml` (FFMQ's recipe); WRAM then matches the interpreter every frame |
| 2026-12-15 | `$80:8065` main-loop scheduler | Open | 88% of remaining interpreted cycles: compiled, but entered once from reset so it never re-enters compiled code | Next: see how FFMQ handled its main loop (late-NMI event stop, resume) |
| 2026-12-15 | `$80:814A`, `$8B:EB52`, `$8B:EC9B` | Open | Decode conflicts: the game starts instructions inside compiled instructions (width or inline argument) | Check each |
