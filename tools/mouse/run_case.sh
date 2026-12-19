#!/usr/bin/env bash
# Mouse-in-menus test: tools/mouse/run_case.sh <case> <out_dir>
# Loads the case's save state (a playtest mark, from $BOF_STATES, default build/diagnostics), plays the host script
# (pad presses, "until" RAM checks, dumps) and the mouse script (BOF_MOUSE_SCRIPT), headless and unpaced.
# Passes when every "until" in the host script was met: the game's own cursor byte reached the hovered item.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
CASE="${1:?case name (tools/mouse/cases/<case>.host)}"; OUT="${2:?output directory}"
C="$HERE/tools/mouse/cases/$CASE"
EXE="${BOF_EXE:-$HERE/build/BreathOfFireSNESRecomp.exe}"
STATES="${BOF_STATES:-$HERE/build/diagnostics}"
ROM="${BOF_ROM:?BOF_ROM = your own Breath of Fire (USA) ROM}"
towin() { if command -v cygpath >/dev/null 2>&1; then cygpath -w "$1"; else echo "$1"; fi; }
mkdir -p "$OUT/data"; OUT="$(cd "$OUT" && pwd)"
STATE="$(tr -d '\r\n' < "$C.state")"
case "$STATE" in
  party:*)   # a full party made by tools/test/party_state.sh <chapter>, kept in $STATES/party-<chapter>
    CH="${STATE#party:}"; STATE="$STATES/party-$CH/data/saves/save1.sav"
    [ -f "$STATE" ] || "$HERE/tools/test/party_state.sh" "$ROM" "$STATES/party-$CH" "$CH" >/dev/null ;;
  *) STATE="$STATES/$STATE" ;;
esac
MOUSE="$C.mouse"; [ -f "$MOUSE" ] || MOUSE=/dev/null
grep -v '^#' "$C.host" > "$OUT/host.txt"
ENCOUNTERS=off; [ -f "$C.encounters" ] && ENCOUNTERS="$(tr -d '\r\n' < "$C.encounters")"
SNESRECOMP_DUMP_DIR="$(towin "$OUT")" BOF_ENCOUNTERS="$ENCOUNTERS" BOF_MOUSE_LOG=1 BOF_MOUSE_SCRIPT="$(towin "$MOUSE")" \
SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy timeout 600 "$EXE" --no-launcher --rom "$ROM" \
  --data-dir "$(towin "$OUT/data")" --load-state "$(towin "$STATE")" --unpaced --script "$(towin "$OUT/host.txt")" \
  > "$OUT/run.log" 2>&1 || true
if [ -f "$C.nopress" ] && grep -q "^\[mouse\].* press " "$OUT/run.log"; then
  echo "FAIL $CASE: the mouse pressed a button"; grep "^\[mouse\].* press " "$OUT/run.log" | head -3; exit 1; fi
if grep -q "exit: script quit" "$OUT/run.log"; then echo "PASS $CASE"; else
  echo "FAIL $CASE: $(grep -o 'exit: .*' "$OUT/run.log" | tail -1)"; grep "^script f=" "$OUT/run.log" | tail -3; exit 1; fi
