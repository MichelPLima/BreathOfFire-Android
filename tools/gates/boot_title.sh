#!/usr/bin/env bash
# Headless boot check: run from power-on to the title logo and keep screenshots.
# Usage: tools/gates/boot_title.sh <rom.sfc> <out_dir> [frames]
# Runs unpaced with dummy video and audio: no window, no sound. About 10 s for 1,500 frames.
set -euo pipefail
ROM="${1:?path to your own Breath of Fire (USA) ROM}"
OUT="${2:?output directory (outside the repo)}"
FRAMES="${3:-1500}"
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
EXE="${BOF_EXE:-$HERE/build/BreathOfFireSNESRecomp.exe}"
mkdir -p "$OUT/shots" "$OUT/data"
towin() { if command -v cygpath >/dev/null 2>&1; then cygpath -w "$1"; else echo "$1"; fi; }
SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy \
SNESRECOMP_SCREENSHOT_DIR="$(towin "$OUT/shots")" SNESRECOMP_SCREENSHOT_FROM=$((FRAMES - 60)) \
"$EXE" --no-launcher --rom "$ROM" --data-dir "$(towin "$OUT/data")" \
  --unpaced --exit-at-frame "$FRAMES" > "$OUT/run.log" 2>&1
grep -q "exit: RUN_FRAMES reached after $FRAMES frames" "$OUT/run.log" || { echo "FAIL: did not reach frame $FRAMES"; tail -5 "$OUT/run.log"; exit 1; }
grep -o '"dispatch_misses":[0-9]*' "$OUT/run.log" | tail -1
echo "OK: $FRAMES frames; last screenshots in $OUT/shots"
