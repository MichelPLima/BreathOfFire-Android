#!/usr/bin/env bash
# Headless checks for SORT ITEMS / AUTO-SORT (src/bof_gamedata.c) and EQUIP: COMPARE GEAR (src/bof_menuinfo.c).
# Usage: tools/test/inventory_tests.sh <rom.sfc> <out_dir>
# Builds chapter-5 and chapter-2 party states (tools/test/party_state.sh), then runs unpaced with dummy video and
# audio, at most four game processes at a time; a few minutes in all.
#   Sort:  bag dumps before and after over six bags (two crafted, one full 64, two natural, the option off), checked
#          for: same total of every item, the game's category order then index, stacks of at most 9 (only where the
#          game's merge would stack), empties last, slots past the bag's size untouched, a second sort changes
#          nothing, and a refusal while the item list is open. The game then reads the sorted bag: the item list is
#          drawn from it (frame buffers in <out>/*/dumps) and a Herb used from a merged stack takes one off it.
#   Equip: for every piece of gear tried, the stats the compare predicted while the cursor was on it (BOF_MENU_LOG)
#          equal the stats the game stores once it is equipped: weapons, shields, body, helmets, accessories in
#          either Etc. slot, and Ox's two-handed hammers (which take the shield off).
set -euo pipefail
ROM="${1:?path to your own Breath of Fire (USA) ROM}"
OUT="${2:?output directory (outside the repo)}"
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
EXE="${BOF_EXE:-$HERE/build/BreathOfFireSNESRecomp.exe}"
towin() { if command -v cygpath >/dev/null 2>&1; then cygpath -w "$1"; else echo "$1"; fi; }
mkdir -p "$OUT"
"$HERE/tools/test/party_state.sh" "$ROM" "$OUT/party5" 5 >/dev/null
"$HERE/tools/test/party_state.sh" "$ROM" "$OUT/party2" 2 >/dev/null

# run NAME SCRIPT STATE [VAR=value ...]: one headless run; dumps go to $OUT/NAME/dumps, the log to $OUT/NAME.log.
run() {
    local name=$1 script=$2 state=$3; shift 3
    rm -rf "$OUT/$name"; mkdir -p "$OUT/$name/data" "$OUT/$name/dumps"
    env SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy SNESRECOMP_DUMP_DIR="$(towin "$OUT/$name/dumps")" BOF_BAG_SORT_LOG=1 \
        BOF_MENU_LOG=1 "$@" "$EXE" --no-launcher --unpaced --data-dir "$(towin "$OUT/$name/data")" \
        --load-state "$(towin "$OUT/$state/data/saves/save1.sav")" --script "$(towin "$OUT/$script")" "$ROM" \
        > "$OUT/$name.log" 2>&1
}

python - "$OUT" <<'EOF'
import sys
out = sys.argv[1]
def words(ws, base=0x5140):   # the script's poke takes a short hex string: eight words a line
    return "".join(f"poke {base + 2 * i:04X} " + "".join(f"{w & 0xFF:02x}{w >> 8:02x}" for w in ws[i:i + 8]) + "\n"
                   for i in range(0, len(ws), 8))
# Split stacks (Herb 3+4+5, Cure 5+9, Apple 2+7), key items, gear, gaps, an empty word with an id left in it, two
# Sardines (index $47: never stacks), and junk in slots 50 and 63, past a 48-slot bag.
messy = [0x0308, 0, 0x2140, 0x0408, 0x012E, 0x0509, 0x1100, 0, 0x0508, 0x0909, 0x013C, 0x0219, 0x0719, 0x0155, 0x0008,
         0x2164, 0x1111, 0x0147, 0x0147, 0x0166] + [0] * 30 + [0x0108] + [0] * 12 + [0x2140]
pool = [0x0108, 0x0308, 0x0909, 0x0209, 0x010A, 0x0119, 0x0619, 0x012E, 0x013B, 0x0143, 0x0155, 0x1100, 0x1121, 0x115D,
        0x2140, 0x2164, 0x210A, 0x0127, 0x0131, 0x2186, 0x0147, 0x0173, 0x011F, 0x041F]
full = [pool[(i * 7) % len(pool)] for i in range(64)]
open(f"{out}/messy.hex", "w").write(" ".join(f"{w:04X}" for w in messy))
# Field menu -> Item -> Use list (cursor on the first slot); then Use on Ryu.
items = "press x 4\nwait 90\npress b 2\nwait 30\npress left 2\nwait 20\npress left 2\nwait 20\npress a 2\nwait 90\npress a 2\nwait 40\n"
# SORT ITEMS NOW is pressed before real frame 60 of the session (BOF_BAG_SORT_AT=60; the script starts about 20
# frames in): b0 is taken before it, b1 after. The check below also compares the logged frames.
open(f"{out}/walk48.txt", "w").write("wait 10\npoke 5480 00\n" + words(messy) + "wait 20\ndump b0\nwait 30\ndump b1\n" + items + "dump b2\nquit\n")
open(f"{out}/walk.txt", "w").write("wait 30\ndump b0\nwait 30\ndump b1\n" + items + "dump b2\nquit\n")
open(f"{out}/twice.txt", "w").write("wait 10\npoke 5480 00\n" + words(messy) + "wait 20\ndump b0\nwait 30\ndump b1\nwait 30\ndump b2\nquit\n")
# The item list is open from about frame 320 of the session (b0 at ~355); SORT ITEMS NOW at 370 must be refused.
open(f"{out}/refuse.txt", "w").write("wait 10\n" + words(full) + "wait 20\n" + items + "dump b0\nwait 40\ndump b1\nquit\n")
# AUTO-SORT: a full 64-slot bag sorts when the field menu opens; then a Herb is used on Ryu (HP 10).
open(f"{out}/auto.txt", "w").write("wait 10\n" + words(full) + "poke 104E 0a00\nwait 20\ndump b0\n" + items +
                                   "dump b1\npress a 2\nwait 40\npress a 2\nwait 60\ndump b2\nquit\n")

# Equip: the cursor stays on bag slot 0; each item is poked there, looked at (h), equipped (q). For an accessory the
# game asks which Etc. slot: ":A" takes the one it offers, ":R"/":L" moves first.
def equip(name, downs, gear):
    s = "wait 10\npress x 4\nwait 90\npress b 2\nwait 30\npress left 2\nwait 30\npress a 2\nwait 40\n"
    s += "press down 2\nwait 20\n" * downs + "press a 2\nwait 60\n"
    for i, it in enumerate(gear):
        w, _, acc = it.partition(":")
        v = int(w, 16)
        s += f"poke 5140 {v & 0xFF:02x}{v >> 8:02x}\nwait 10\ndump h{i}\npress a 2\nwait 40\n"
        if acc:   # once the game asks which slot, the compare shows the slot under its cursor: r is the prediction then
            s += {"A": "", "R": "press right 2\nwait 20\n", "L": "press left 2\nwait 20\n"}[acc] + f"dump r{i}\npress a 2\nwait 40\n"
        s += f"dump q{i}\n"
    open(f"{out}/{name}.txt", "w").write(s + "quit\n")
equip("eq_ryu", 0, "115D 2140 210A 2164 2119 1100 013C:A 0127:A 0131:R 2186:A 215C".split())
equip("eq_ox", 2, "1122 1121 1123 1120 0127:R 2142:A".split())
equip("eq_nina", 1, "0127:A 210F 2142:L 2145:A".split())
EOF

run walk48 walk48.txt party5 BOF_BAG_SORT_AT=60 & run twice twice.txt party5 BOF_BAG_SORT_AT=60,90 &
run refuse refuse.txt party5 BOF_BAG_SORT_AT=370 & run auto auto.txt party5 BOF_BAG_SORT=on & wait
run off auto.txt party5 BOF_BAG_SORT=off & run walk5 walk.txt party5 BOF_BAG_SORT_AT=60 &
run walk2 walk.txt party2 BOF_BAG_SORT_AT=60 & run eq_ryu eq_ryu.txt party5 & wait
run eq_ox eq_ox.txt party5 & run eq_nina eq_nina.txt party5 & wait

python - "$OUT" <<'EOF'
import re, sys
out = sys.argv[1]
fails = []
def check(ok, what): print(("PASS " if ok else "FAIL ") + what); ok or fails.append(what)
def wram(name, tag): return open(f"{out}/{name}/dumps/{tag}.wram.bin", "rb").read()
def bag(b): return [b[0x5140 + 2 * i] | b[0x5141 + 2 * i] << 8 for i in range(64)]
def cnt(w): return (w >> 8) & 15
def totals(ws):
    t = {}
    for w in ws:
        if cnt(w): t[w & 0xF0FF] = t.get(w & 0xF0FF, 0) + cnt(w)
    return t
def stack(w): return not (w & 0x3000) and (w & 0x7F) < 0x20
def key(w): return ((w >> 12) & 3, w & 0xFF, w & 0xF0FF)
def sorted_ok(before, after, n, what):
    a, b = after[:n], before[:n]
    used = [w for w in a if cnt(w)]
    check(totals(a) == totals(b), f"{what}: every item's total is unchanged ({sum(totals(b).values())} items, {len(totals(b))} kinds)")
    check(all(cnt(w) for w in a[:len(used)]) and not any(cnt(w) for w in a[len(used):]), f"{what}: no gaps, empties last")
    check(all(key(used[i]) <= key(used[i + 1]) for i in range(len(used) - 1)), f"{what}: items, weapons, armour, each by index")
    per = {}
    for w in used: per.setdefault(w & 0xF0FF, []).append(cnt(w))
    good = all((len(c) == (sum(c) + 8) // 9 and max(c) <= 9) if stack(k) else c == [cnt(w) for w in b if cnt(w) and w & 0xF0FF == k]
               for k, c in per.items())
    check(good, f"{what}: stacks merged 9 at most where the game stacks; the rest word for word")
    check(after[n:] == before[n:], f"{what}: slots past the bag's {n} untouched")
def log(name): return open(f"{out}/{name}.log").read()
def frame(name, pat):   # the frame of the first log line matching pat
    m = re.search(r"f=(\d+) " + pat, log(name))
    return int(m.group(1)) if m else -1
def between(name, sort_pat="bag sorted"):
    return frame(name, "dump b0") < frame(name, sort_pat) < frame(name, "dump b1")

b0, b1 = bag(wram("walk48", "b0")), bag(wram("walk48", "b1"))
check("SORT ITEMS NOW (allowed)" in log("walk48") and between("walk48"), "walk48: SORT ITEMS NOW allowed while walking, sorted between dumps b0 and b1")
sorted_ok(b0, b1, 48, "walk48 (crafted, 48 slots)")
check(b1[:11] == [0x0908, 0x0308, 0x0909, 0x0509, 0x0919, 0x012E, 0x013C, 0x0147, 0x0147, 0x0155, 0x0166], f"walk48: expected order {[f'{w:04X}' for w in b1[:15]]}")
check(bag(wram("walk48", "b2")) == b1, "walk48: opening the item list leaves the sorted bag as it is")
t0, t1, t2 = (bag(wram("twice", t)) for t in ("b0", "b1", "b2"))
check(between("twice") and log("twice").count("SORT ITEMS NOW (allowed)") == 2 and t1 != t0 and t2 == t1 and log("twice").count("bag sorted") == 1, "twice: a second SORT ITEMS NOW changes nothing")
r0, r1 = bag(wram("refuse", "b0")), bag(wram("refuse", "b1"))
lst = wram("refuse", "b0")
check(lst[0x0F0C] == 0xD2 and lst[0x0F02] == 0x08, "refuse: the item list is open")
check(between("refuse", r"SORT ITEMS NOW \(refused\)") and r0 == r1 and "bag sorted" not in log("refuse"), "refuse: not while the item list is open")
a0, a1, a2 = (wram("auto", t) for t in ("b0", "b1", "b2"))
check("bag sorted (auto-sort)" in log("auto"), "auto: AUTO-SORT sorts when the field menu opens")
sorted_ok(bag(a0), bag(a1), 64, "auto (full 64)")
hp = lambda b: b[0x104E] | b[0x104F] << 8
check(bag(a2)[0] == bag(a1)[0] - 0x100 and bag(a2)[1:] == bag(a1)[1:] and hp(a2) > hp(a1), f"auto: a Herb used from the merged stack: {bag(a1)[0]:04X} -> {bag(a2)[0]:04X}, HP {hp(a1)} -> {hp(a2)}")
o0, o1 = bag(wram("off", "b0")), bag(wram("off", "b1"))
check(o0 == o1 and "bag sorted" not in log("off"), "off: with the option off the bag is untouched")
for n in ("walk5", "walk2"):
    w0, w1 = bag(wram(n, "b0")), bag(wram(n, "b1"))
    check(between(n), f"{n}: sorted between dumps b0 and b1")
    size = 64 if wram(n, "b0")[0x5480] & 1 else 48
    sorted_ok(w0, w1, size, f"{n} (natural bag, {size} slots)")

def equip_check(name, blk, count):
    cur, at, ok = None, {}, 0
    for line in log(name).splitlines():
        m = re.search(r"item (\w+) slot \d acc \w+: ATK \d+->(\d+) DEF \d+->(\d+) ACT \d+->(\d+) INT \d+->(\d+) FATE \d+->(\d+)", line)
        if m: cur = (m.group(1), tuple(map(int, m.groups()[1:])))
        m = re.search(r"dump [hr](\d+)", line)
        if m: at[int(m.group(1))] = cur
    for i in range(count):
        b = wram(name, f"q{i}"); o = blk
        got = (b[o + 0x5D] | b[o + 0x5E] << 8, b[o + 0x5F] | b[o + 0x60] << 8, b[o + 0x62], b[o + 0x61], b[o + 0x63])
        p = at.get(i)
        if p and p[1] == got: ok += 1
        else: print(f"     {name} #{i}: predicted {p}, game stores {got}")
    check(ok == count, f"{name}: the compare's prediction equals the game's stats after equipping, {ok}/{count}")
equip_check("eq_ryu", 0x1000, 11)
equip_check("eq_ox", 0x1140, 6)
equip_check("eq_nina", 0x10A0, 4)
b = wram("eq_ox", "q0")
check((b[0x116A] | b[0x116B] << 8) == 0, "eq_ox: the two-handed hammer took the shield off, as predicted")
sys.exit(1 if fails else 0)
EOF
