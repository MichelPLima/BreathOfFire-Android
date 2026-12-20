"""Packs tools/apworld/bof into bof.apworld (a zip whose top folder is bof/), the file Archipelago's
custom_worlds folder takes.

    python tools/apworld/build_apworld.py [--out dist/bof.apworld]

Tests and caches are left out. The world's version comes from bof/archipelago.json; the packed manifest gets the
container version fields Archipelago's own packer adds."""
from __future__ import annotations

import argparse
import json
import os
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "bof")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(HERE, "..", "..", "dist", "bof.apworld"))
    args = ap.parse_args()
    out = os.path.abspath(args.out)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    tmp = out + ".tmp"
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as z:
        for root, dirs, files in os.walk(SRC):
            dirs[:] = sorted(d for d in dirs if d not in ("__pycache__", "test"))
            for f in sorted(files):
                if f.endswith((".pyc", ".pyo")):
                    continue
                path = os.path.join(root, f)
                arc = "bof/" + os.path.relpath(path, SRC).replace(os.sep, "/")
                info = zipfile.ZipInfo(arc, date_time=(2026, 1, 1, 0, 0, 0))   # same bytes for the same sources
                info.compress_type = zipfile.ZIP_DEFLATED
                info.external_attr = 0o644 << 16
                with open(path, "rb") as fh:
                    body = fh.read()
                if arc == "bof/archipelago.json":
                    # A packaged world's manifest also names the container format (Archipelago worlds/Files.py,
                    # APWorldContainer: version 7, compatible_version 7), as its "Build APWorlds" component writes.
                    manifest = json.loads(body)
                    manifest.update({"version": 7, "compatible_version": 7})
                    body = (json.dumps(manifest, indent=4) + "\n").encode()
                z.writestr(info, body)
    os.replace(tmp, out)
    version = json.load(open(os.path.join(SRC, "archipelago.json"), encoding="utf-8"))["world_version"]
    print(f"bof.apworld {version} -> {out}")


if __name__ == "__main__":
    main()
