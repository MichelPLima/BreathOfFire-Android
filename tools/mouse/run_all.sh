#!/usr/bin/env bash
# All mouse cases, at most 4 game processes at once: tools/mouse/run_all.sh <out_dir>
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; OUT="${1:?output directory}"; fail=0; n=0
for c in "$HERE"/cases/*.host; do
  name="$(basename "$c" .host)"
  "$HERE/run_case.sh" "$name" "$OUT/$name" > "$OUT.$name.result" 2>&1 &
  n=$((n + 1)); if [ $((n % 4)) -eq 0 ]; then wait; fi
done
wait
for r in "$OUT".*.result; do cat "$r"; grep -q '^PASS' "$r" || fail=1; rm -f "$r"; done
exit $fail
