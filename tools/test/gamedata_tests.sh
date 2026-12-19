#!/usr/bin/env bash
# Headless checks for src/bof_gamedata.c: full bag, Nina's EXP curve and the damage overflow fix, each with the
# option off and on. Builds a chapter-5 party state first (tools/test/party_state.sh).
# Usage: tools/test/gamedata_tests.sh <rom.sfc> <out_dir>
# Unpaced, dummy video and audio: no window, no sound; at most two game processes at a time; about a minute.
# Optional: REF_EXE=<a build without these options> also checks that "off" leaves WRAM and the picture identical.
set -euo pipefail
ROM="${1:?path to your own Breath of Fire (USA) ROM}"
OUT="${2:?output directory (outside the repo)}"
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
EXE="${BOF_EXE:-$HERE/build/BreathOfFireSNESRecomp.exe}"
towin() { if command -v cygpath >/dev/null 2>&1; then cygpath -w "$1"; else echo "$1"; fi; }
mkdir -p "$OUT"
"$HERE/tools/test/party_state.sh" "$ROM" "$OUT/party" 5 >/dev/null
STATE="$OUT/party/data/saves/save1.sav"

# run NAME SCRIPT [VAR=value ...]: one headless run from the party state; dumps go to $OUT/NAME/dumps.
run() {
    local name=$1 script=$2 exe=${RUN_EXE:-$EXE}; shift 2
    rm -rf "$OUT/$name"; mkdir -p "$OUT/$name/data" "$OUT/$name/dumps"
    env SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy SNESRECOMP_DUMP_DIR="$(towin "$OUT/$name/dumps")" "$@" \
        "$exe" --no-launcher --unpaced --data-dir "$(towin "$OUT/$name/data")" --load-state "$(towin "$STATE")" \
        --script "$(towin "$OUT/$script")" "$ROM" > "$OUT/$name.log" 2>&1
}

python - "$OUT" <<'EOF'
import sys
out = sys.argv[1]
walk = "".join("press left 40\npress right 40\n" for _ in range(6))
# A battle on the world map (encounter rate 16x), Fight forced, Nina kept alive so she gets EXP.
battle = walk + "until 0C89 != 00 600\nwait 60\nforcepoke 0F04 00\nforcepoke 10EE a600\n"
mash = lambda n: "press a 3\nwait 25\n" * n
open(f"{out}/nina.txt", "w").write("wait 10\npoke 10F4 d0fb01\nwait 5\n" + battle + mash(150) + "wait 200\ndump b1\nquit\n")
open(f"{out}/nina2.txt", "w").write("wait 10\npoke 10F4 007102\nwait 5\n" + battle + mash(150) + "wait 200\ndump b1\nquit\n")
# Ryu's ATK held at 700 (as a zombie with 350 ATK would have) for the whole battle.
open(f"{out}/dmg.txt", "w").write("wait 10\n" + battle + "forcepoke 105D bc02\n" + mash(60) + "dump d1\nquit\n")
# Bag: before Ox (flag 0 clear), 48 Herbs, item list opened and scrolled to the end.
open(f"{out}/bag.txt", "w").write("wait 10\npoke 5480 00\npoke 5140 " + "0801" * 48 + "\nwait 20\npress x 4\nwait 90\n"
    "press b 2\nwait 30\npress left 2\nwait 20\npress left 2\nwait 20\npress a 2\nwait 90\npress a 2\nwait 40\n"
    "press down 200\nwait 30\ndump m1\nquit\n")
EOF

run nina_off nina.txt BOF_ENCOUNTER_RATE=16 & run nina_on nina.txt BOF_ENCOUNTER_RATE=16 BOF_NINA_EXP=smooth & wait
run nina2_on nina2.txt BOF_ENCOUNTER_RATE=16 BOF_NINA_EXP=smooth & run bag_off bag.txt & wait
run bag_on bag.txt BOF_FULL_BAG=on & wait
run dmg_off dmg.txt BOF_ENCOUNTER_RATE=16 SNESRECOMP_WLOG_ADDR="0F14:0F15:$(towin "$OUT/dmg_off.w")" &
run dmg_on dmg.txt BOF_ENCOUNTER_RATE=16 BOF_FIX_DAMAGE_OVERFLOW=on SNESRECOMP_WLOG_ADDR="0F14:0F15:$(towin "$OUT/dmg_on.w")" & wait
if [ -n "${REF_EXE:-}" ]; then
    RUN_EXE="$REF_EXE" run nina_ref nina.txt BOF_ENCOUNTER_RATE=16 & RUN_EXE="$REF_EXE" run bag_ref bag.txt & wait
fi

python - "$OUT" "${REF_EXE:-}" <<'EOF'
import sys, re
out, ref = sys.argv[1], sys.argv[2]
def wram(name, tag): return open(f"{out}/{name}/dumps/{tag}.wram.bin", "rb").read()
def nina(name):
    b = wram(name, "b1"); o = 0x10A0
    return b[o + 0x4A], b[o + 0x54] | b[o + 0x55] << 8 | b[o + 0x56] << 16
fails = []
def check(ok, what): print(("PASS " if ok else "FAIL ") + what); ok or fails.append(what)
off, on, on2 = nina("nina_off"), nina("nina_on"), nina("nina2_on")
check(off[0] == 30 and off[1] > 130000, f"Nina original: 130,000+ EXP reaches Lv 30 {off}")
check(on[0] == 29 and on[1] == off[1], f"Nina smooth: same EXP stays Lv 29 (next level now 152,400) {on}")
check(on2[0] == 30, f"Nina smooth: 160,000+ EXP reaches Lv 30 {on2}")
fb = lambda n: open(f"{out}/{n}/dumps/m1.fb.bgrx", "rb").read()
check(fb("bag_off") != fb("bag_on"), "full bag: the item list scrolls past slot 48 only with the option on")
def hits(name):   # damage values written to $0F14 by the physical-hit routine
    vals = []
    for line in open(f"{out}/{name}.w"):
        m = re.search(r"0F14=([0-9A-F]{4}) w2", line)
        if m: vals.append(int(m.group(1), 16))
    return vals
d_off, d_on = hits("dmg_off"), hits("dmg_on")
check(bool(d_off) and bool(d_on) and max(d_on) > max(d_off), f"damage fix: 700-ATK hits stronger with it on (max {max(d_off or [0])} -> {max(d_on or [0])})")
if ref:
    for n, t in (("nina", "b1"), ("bag", "m1")):
        check(wram(n + "_ref", t) == wram(n + "_off", t), f"{n}: option off leaves WRAM identical to the reference build")
sys.exit(1 if fails else 0)
EOF
