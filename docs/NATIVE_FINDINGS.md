# Native-code findings

One line per finding from closing native gaps (milestone 5 onward): where, verdict, cause, and what was
done. `docs/NATIVE_CODE.md` has the measurements; this is the running list behind them.

| Date | PC | Verdict | Cause | Action |
|---|---|---|---|---|
| 2026-12-15 | `$8A:C409` (in `$8A:C400`, per-map event dispatcher, `JSR ($C410,X)` on map id `$0C8E`) | Game config + engine bug | Static seed recovered 256 of the table's 496 entries. Maps `>= $100` took the out-of-range path, which runs the live pointer interpreted but **drops its return status** (`(void)interp_tier_run_call_frame`), so a handler that waits for a frame was treated as returned: the stone scene on map `$1BE` hung (cutscene mode, no box). Found by deny-gate bisection (7,979 routines, 6 rounds); the per-call oracle passed its first 4 calls, which were in-range | `indirect_dispatch c409 496 idx:X tables:c410` in `recomp/bank0a.cfg`. Engine issue (status dropped on the out-of-range path; the pointer-switch default skips the call silently) reported to the snesrecomp session |
