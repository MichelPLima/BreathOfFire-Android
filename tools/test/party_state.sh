#!/usr/bin/env bash
# Make a save state with a full party for headless tests, using the game's own chapter starts.
# Usage: tools/test/party_state.sh <rom.sfc> <out_dir> [chapter]
#   chapter 1: Ryu Lv 8 + Nina Lv 7        2: Ryu, Nina, Bo (Lv 12-14)    3: + Karn (Lv 15-17)
#           4: seven members at Lv 24      5: all eight at Lv 29 (default; 100,000 GP, bag at 64)
#   (chapter 7, all eight at Lv 99, returns to the file menu and is not supported.)
# Runs the new-game route (tools/route/seg_name.txt) with BOF_DEBUG_START, which makes the new-game set-up take
# the game's chapter-start branch ($80:F720, src/bof_gamedata.c). Unpaced, dummy video and audio: no window, no
# sound, about 15 s. Result: <out_dir>/data/saves/save1.sav, for --load-state; the party is on the world map.
set -euo pipefail
ROM="${1:?path to your own Breath of Fire (USA) ROM}"
OUT="${2:?output directory (outside the repo)}"
CHAPTER="${3:-5}"
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
EXE="${BOF_EXE:-$HERE/build/BreathOfFireSNESRecomp.exe}"
towin() { if command -v cygpath >/dev/null 2>&1; then cygpath -w "$1"; else echo "$1"; fi; }
rm -rf "$OUT/data"; mkdir -p "$OUT/data"   # a fresh battery save: the route expects the empty file list
python "$HERE/tools/route/exp.py" "$HERE/tools/route/seg_name.txt" "$OUT/party.txt"
# The chapter start skips the prologue, which is where the game stores its default button layout ($7E:500C-F:
# menu, confirm, cancel, status); without it the field menu cannot open. Store the defaults, and clear the debug
# mark the chapter start left in $0121.
printf 'wait 900\nuntil 1001 == 02 3000\npoke 500C 0a050608\npoke 0121 0000\nwait 60\nsavestate 1\nwait 5\nquit\n' >> "$OUT/party.txt"
SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy BOF_DEBUG_START="$CHAPTER" \
"$EXE" --no-launcher --unpaced --data-dir "$(towin "$OUT/data")" --script "$(towin "$OUT/party.txt")" \
  "$ROM" > "$OUT/run.log" 2>&1 || { echo "FAIL: run failed"; tail -5 "$OUT/run.log"; exit 1; }
grep -q "chapter start $CHAPTER" "$OUT/run.log" || { echo "FAIL: chapter start not taken"; exit 1; }
[ -f "$OUT/data/saves/save1.sav" ] || { echo "FAIL: no save state written"; exit 1; }
echo "OK: chapter $CHAPTER party state in $OUT/data/saves/save1.sav"
