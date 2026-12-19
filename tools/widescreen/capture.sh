#!/bin/bash
# capture.sh STATE OUT ASPECT SCRIPT [EVERY]
# Headless, unpaced, silent run from a save state with an input script
# (snesrecomp --script grammar), writing the presented picture every EVERY
# frames (default 10) as OUT/ws-N.ppm plus the ws-N.txt sidecar
# (cam_x cam_y side active map brightness). Needs BOF_EXE and BOF_ROM.
# Extra env (BOF_WS_LOG=2, SNESRECOMP_RUNAHEAD=2, BOF_WS_SHOT_TILES=1 ...) passes through.
set -e
: "${BOF_EXE:?set BOF_EXE to the built BreathOfFireSNESRecomp.exe}"
: "${BOF_ROM:?set BOF_ROM to your own Breath of Fire (USA) ROM}"
STATE=$1 OUT=$2 ASPECT=$3 SCRIPT=$4 EVERY=${5:-10}
w() { if command -v cygpath >/dev/null; then cygpath -w "$1"; else echo "$1"; fi; }
rm -rf "$OUT"; mkdir -p "$OUT"
SHOTS=$(python3 -c "print(','.join('+%d' % i for i in range(0, 200000, $EVERY)))" 2>/dev/null ||
        python -c "print(','.join('+%d' % i for i in range(0, 200000, $EVERY)))")
BOF_WS=1 BOF_WS_ASPECT="$ASPECT" BOF_WS_SHOT="$SHOTS" BOF_WS_SHOT_DIR="$(w "$OUT")" \
SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy \
  "$BOF_EXE" --no-launcher --rom "$BOF_ROM" --data-dir "$(w "$OUT")" --load-state "$(w "$STATE")" \
  --unpaced --script "$(w "$SCRIPT")" > "$OUT/log" 2>&1
