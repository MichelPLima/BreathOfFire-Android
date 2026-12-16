#!/usr/bin/env python3
"""Split a translation patch's changes into code and data, for the language layer.

Applies an IPS patch to an in-memory copy of the USA ROM (the ROM file is only read) and lists every run of
changed bytes, marking a run as code when any of its bytes is part of an instruction the recompiler decoded
(build/native_coverage.json). Nothing is written except the report.

    python tools/i18n/patch_scan.py --rom <usa.sfc> --ips <patch.ips> [--headered] \
        --coverage build/native_coverage.json [--json out.json]

The report holds addresses and counts only, never patch or ROM bytes.
"""
import argparse
import hashlib
import json
import sys


def apply_ips(rom, ips, headered):
    if ips[:5] != b"PATCH":
        sys.exit("not an IPS file")
    out = bytearray(rom)
    shift = 0x200 if headered else 0
    i = 5
    while True:
        if ips[i:i + 3] == b"EOF":
            break
        off = int.from_bytes(ips[i:i + 3], "big") - shift
        size = int.from_bytes(ips[i + 3:i + 5], "big")
        i += 5
        if size == 0:
            size = int.from_bytes(ips[i:i + 2], "big")
            data = ips[i + 2:i + 3] * size
            i += 3
        else:
            data = ips[i:i + size]
            i += size
        if off < 0:
            continue  # writes into a copier header
        if off + size > len(out):
            out.extend(b"\0" * (off + size - len(out)))
        out[off:off + size] = data
    return bytes(out)


def lorom(off):
    return ((0x80 | (off >> 15)) << 16) | 0x8000 | (off & 0x7FFF)


def code_bytes(coverage):
    cov = json.load(open(coverage))
    code = set()
    for node in cov["nodes"].values():
        for pc, length, *_ in node.get("insns", []):
            bank, addr = (pc >> 16) & 0x7F, pc & 0xFFFF
            if addr < 0x8000:
                continue
            base = (bank << 15) | (addr & 0x7FFF)
            code.update(range(base, base + length))
    return code


def runs(a, b):
    n = max(len(a), len(b))
    start = None
    for i in range(n + 1):
        diff = i < n and (i >= len(a) or i >= len(b) or a[i] != b[i])
        if diff and start is None:
            start = i
        elif not diff and start is not None:
            yield start, i
            start = None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rom", required=True)
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--ips")
    src.add_argument("--image", help="an already patched image (for formats other than IPS, e.g. UPS)")
    ap.add_argument("--headered", action="store_true")
    ap.add_argument("--coverage", required=True)
    ap.add_argument("--json")
    ap.add_argument("--gap", type=int, default=16, help="merge runs closer than this")
    a = ap.parse_args()
    rom = open(a.rom, "rb").read()
    out = open(a.image, "rb").read() if a.image else apply_ips(rom, open(a.ips, "rb").read(), a.headered)
    code = code_bytes(a.coverage)

    merged = []
    for s, e in runs(rom, out):
        if merged and s - merged[-1][1] < a.gap and (s >= len(rom)) == (merged[-1][0] >= len(rom)):
            merged[-1][1] = e
        else:
            merged.append([s, e])
    report = {
        "out_sha256": hashlib.sha256(out).hexdigest(),
        "out_size": len(out),
        "headered": a.headered,
        "runs": [],
    }
    for s, e in merged:
        nc = sum(1 for x in range(s, e) if x in code)
        kind = "expansion" if s >= len(rom) else ("code" if nc else "data")
        report["runs"].append({"off": s, "end": e, "lorom": "%06X" % lorom(s), "len": e - s,
                               "kind": kind, "code_bytes": nc})
    tot = {}
    for r in report["runs"]:
        tot[r["kind"]] = tot.get(r["kind"], 0) + r["len"]
    report["totals"] = tot
    print("sha256", report["out_sha256"], "size", len(out), "totals", tot)
    for r in report["runs"]:
        if r["kind"] == "code":
            print("  code run %s len %d (%d instruction bytes)" % (r["lorom"], r["len"], r["code_bytes"]))
    if a.json:
        json.dump(report, open(a.json, "w"), indent=1)


if __name__ == "__main__":
    main()
