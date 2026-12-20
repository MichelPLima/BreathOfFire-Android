#!/usr/bin/env python3
"""Summarise a playtest progress file (diagnostics/progress-<t>.txt, written by src/bof_progress.c).

    python tools/progress_summary.py diagnostics/progress-<t>.txt [--ra ra_notes.txt]

Prints: gives grouped by source (call site), shop buys, party, battles (boss/scripted first), messages
before each give, and flags in first-set order with their labels. --ra adds RetroAchievements code-note text
for flag bytes when you have a local copy of those notes (UTF-8 or UTF-16, "### 0x005400" headings); nothing
is fetched.
"""
import argparse
import collections
import re
import sys


def read_text(path):
    raw = open(path, "rb").read()
    if raw[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return raw.decode("utf-16")
    return raw.decode("utf-8", "replace")


def ra_notes(path):
    notes = {}
    cur = None
    for line in read_text(path).splitlines():
        m = re.match(r"###\s+0x([0-9a-fA-F]+)", line)
        if m:
            cur = int(m.group(1), 16) & 0xFFFF
            continue
        if cur is not None and line.strip().startswith("```"):
            notes[cur] = line.strip().strip("`").strip()
            cur = None
    return notes


def ra_bit(note, bit):
    m = re.search(r"Bit %d = (.*?)(?= Bit \d+ =|$)" % bit, note or "")
    return m.group(1).strip() if m else ""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("file")
    ap.add_argument("--ra", help="local RetroAchievements code notes, for flag labels")
    a = ap.parse_args()
    notes = ra_notes(a.ra) if a.ra else {}

    events = []
    for line in read_text(a.file).splitlines():
        if not line or line.startswith("#"):
            continue
        p = line.split(" ", 5)
        if len(p) < 5:
            continue
        events.append((int(p[0]), p[1], p[2], p[3], p[4], p[5] if len(p) > 5 else ""))

    kinds = collections.Counter(e[1] for e in events)
    print("%s: %d events (%s)" % (a.file, len(events), ", ".join("%s %d" % kv for kv in sorted(kinds.items()))))

    last_text = None
    gives = collections.OrderedDict()
    for f, k, m, x, y, d in events:
        if k == "TEXT":
            last_text = (f, d.split()[0])
        elif k == "GIVE":
            src = re.search(r"from=(\S+)", d)
            src = src.group(1) if src else "?"
            what = re.sub(r"\s*via=\S+\s*from=\S+", "", d)
            msg = " msg %s" % last_text[1] if last_text and f - last_text[0] < 900 else ""
            gives.setdefault(src, []).append("frame %d map %s (%s,%s): %s%s" % (f, m, x, y, what, msg))
    print("\n== Gives by source (call site), %d sources" % len(gives))
    for src, lst in gives.items():
        print("  %s  x%d" % (src, len(lst)))
        for s in lst:
            print("      " + s)

    for title, kind in (("Shop buys", "SHOP"), ("Party", ("PARTY", "PARTYOP", "STORY", "DRAGON")),
                        ("Battles", ("BATTLE", "FORMATION"))):
        sel = [e for e in events if (e[1] in kind if isinstance(kind, tuple) else e[1] == kind)]
        print("\n== %s (%d)" % (title, len(sel)))
        for f, k, m, x, y, d in sel:
            if k == "FORMATION":
                continue
            star = " *scripted" if k == "BATTLE" and re.search(r"script (?!00)[0-9A-F]{2}", d) else ""
            print("  %8d map %s (%s,%s) %s %s%s" % (f, m, x, y, k, d, star))

    print("\n== Flags, first set order")
    seen = set()
    for f, k, m, x, y, d in events:
        if k != "FLAG" or not d.startswith("+"):
            continue
        mm = re.match(r"\+ (\S+) \$([0-9A-F]{4})\.(\d)(?: \[(.*)\])?", d)
        if not mm or mm.group(1) in seen:
            continue
        seen.add(mm.group(1))
        addr, bit = int(mm.group(2), 16), int(mm.group(3))
        label = mm.group(4) or ""
        ra = ra_bit(notes.get(addr), bit)
        if ra:
            label = (label + "; " if label else "") + "RA: " + ra
        print("  %8d map %s (%s,%s) %-8s $%04X.%d %s" % (f, m, x, y, mm.group(1), addr, bit, label))
    cleared = [e for e in events if e[1] == "FLAG" and e[5].startswith("-")]
    if cleared:
        print("\n== Flags cleared (%d)" % len(cleared))
        for f, k, m, x, y, d in cleared:
            print("  %8d map %s %s" % (f, m, d))


if __name__ == "__main__":
    sys.exit(main())
