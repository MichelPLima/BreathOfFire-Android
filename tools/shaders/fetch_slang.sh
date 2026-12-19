#!/usr/bin/env bash
# Fetch the optional RetroArch slang shaders and librashader into third_party/ (not committed).
# The build copies them beside the game when configured with -DSNESRECOMP_LIBRASHADER=ON.
#   librashader 0.12.0 (MPL-2.0): github.com/SnowflakePowered/librashader
#   slang-shaders (each shader under its own license, mostly GPL): github.com/libretro/slang-shaders
# Only the folders the presets in assets/shaders-slang/ use are checked out.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TP="$ROOT/third_party"; mkdir -p "$TP/librashader"
if [ ! -f "$TP/librashader/librashader.dll" ]; then
  tmp="$(mktemp -d)"
  curl -sSLf -o "$tmp/l.zip" "https://github.com/SnowflakePowered/librashader/releases/download/librashader-v0.12.0/librashader-x86_64-windows-v0.12.0-optimized.zip"
  unzip -oq "$tmp/l.zip" librashader.dll -d "$TP/librashader"; rm -rf "$tmp"
  curl -sSLf -o "$TP/librashader/LICENSE.md" "https://raw.githubusercontent.com/SnowflakePowered/librashader/master/LICENSE.md"
fi
if [ ! -d "$TP/slang-shaders/.git" ]; then
  git clone -q --depth 1 --filter=blob:none --sparse https://github.com/libretro/slang-shaders.git "$TP/slang-shaders"
fi
git -C "$TP/slang-shaders" sparse-checkout set --no-cone \
  /crt/crt-royale.slangp /crt/crt-guest-advanced.slangp /crt/crt-geom.slangp /crt/crt-easymode.slangp \
  /crt/shaders/crt-royale/ /crt/shaders/guest/advanced/ /crt/shaders/crt-geom.slang /crt/shaders/crt-easymode.slang \
  /blurs/shaders/royale/ /edge-smoothing/scalefx/ /ntsc/blargg.slangp /ntsc/shaders/ /include/ /stock.slang /README.md
echo "slang shaders ready in $TP"
