# Breath of Fire Recomp

A native recompilation of **Breath of Fire** (USA), built on
[snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp).

The game runs natively on your PC from your own ROM, with options the
original never had. Settings live in the Breath of Fire Companion Launcher
(`launcher/`) and in the in-game settings menu.

> **You must legally own a copy of the game.** No ROM data is distributed with
> this project, in the repository or in any release. The recompiled C is
> generated locally from your own copy and is never committed.

## Status

Playable start to finish is the goal; the opening hours are tested
headlessly on every change. Options so far:

- **Widescreen, 16:9 up to 32:9.** Towns, dungeons and the world map are
  widened from the game's own map data, and objects past the old screen edge
  are kept alive so nothing pops in. Battles keep their original 256-pixel
  battle ground (the game has no art past its edges) with a soft blur of it
  in the side areas; menus and screen transitions stay 4:3.
- **Text speed:** Original, Fast (two letters a frame) or Instant.
- **Smooth motion** (off by default): on screens faster than 60 Hz (75, 120,
  144, 240 Hz, variable refresh) the picture between two game frames is drawn
  again with the map and the characters part of the way along, at sub-pixel
  steps, so walking glides. Nothing is blended; battles, menus and doors are
  shown as they are. It costs one frame of input lag, which Run-ahead 1
  cancels. Not while a shader is on.
- **Hold to run:** hold B to walk at twice the speed (off by default).
- **Battle options** (all off by default, so the game plays as the original):
  random battles on/off (bosses and story battles still happen), encounter
  rate from 1/4x to 16x, and EXP and gold multipliers up to 16x (the game
  still caps one battle at 9999). In the in-game settings and the launcher.
- **Shaders** (Settings > Shader, or the launcher): eight built-in presets
  (CRT soft, LCD grid, HQ2x/HQ4x, xBRZ, sharp, warm composite) and, in the
  ready-built release, RetroArch's CRT-Royale, crt-guest-advanced, crt-geom,
  crt-easymode, ScaleFX and Blargg NTSC through librashader. All work in 4:3
  and widescreen.
- **Save anywhere and resume:** save states on Shift+F1 to Shift+F10 (F1 to F10
  load them, F11 opens the menu), and the Companion's "Resume where you left off"
  saves on quit and carries on at the next start (it uses slot 1).
- **Updates:** the Breath of Fire Companion shows its version and checks this
  repository's releases; an update installs beside the old copy and brings your
  settings, saves, music and languages with it.
- Languages, music packs and RetroAchievements: see
  [docs/LANGUAGES.md](docs/LANGUAGES.md), [docs/MUSIC.md](docs/MUSIC.md) and
  [docs/RETROACHIEVEMENTS.md](docs/RETROACHIEVEMENTS.md).

Test tools for the widescreen work are in [tools/widescreen](tools/widescreen).

## ROM identity

| | |
|---|---|
| File | `Breath of Fire (USA).sfc` |
| Publisher | Capcom |
| Developer | — |
| Year | 1994 |
| Mapping | lorom |
| Region | USA (North America) |
| Coprocessor | none |
| CRC32 | `c788b696` |
| SHA-256 | `cbc496a7879ba78f32c51c3df4ba1a1a42f17d78d48a39ea9c709d1ad18cb8df` |

`tools/regen.sh` refuses to run against anything else, so a mismatched
revision fails immediately instead of producing subtly wrong output.

## Build

```sh
git submodule update --init --recursive
bash tools/regen.sh --rom /path/to/Breath of Fire (USA).sfc
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

The ROM does not have to live in the repository — keeping it on your own
drive is the better habit, and `SNESRECOMP_ROM` sets the path once for a
shell. Without either, `tools/regen.sh` finds `Breath of Fire (USA).sfc` at the repo root,
then the path the setup wizard recorded in `rom.cfg`; `.gitignore` blocks
both from ever being committed.

`tools/regen.sh` verifies the ROM, generates `src/gen/*.c`, and re-syncs
`recomp/funcs.h`. Re-run it whenever you change anything under `recomp/`.

The RetroArch slang shaders are optional third-party files, not part of this
repository: `bash tools/shaders/fetch_slang.sh` downloads librashader and the
needed slang-shaders folders into `third_party/`, and configuring with
`-DSNESRECOMP_LIBRASHADER=ON` copies them beside the game.

A ready-built Windows release (game, Companion, shaders, docs; never a ROM) is
made with `BOF_ROM=/path/to/rom scripts/package_release.sh`, which writes
`dist/breathoffire-<version>-windows-x64.zip`, its `.sha256`, and
`recomplauncher.json` for RecompLauncher.

## Run

```sh
./build/BreathOfFireSNESRecomp                     # launcher picks the ROM
./build/BreathOfFireSNESRecomp /path/to/Breath of Fire (USA).sfc # or name it and skip the launcher
```

With no ROM on the command line the game opens the ROM cached in `rom.cfg` beside the executable,
or asks for one with a native file picker. Settings live in the Companion Launcher (`launcher/`)
and the in-game settings menu. This project does not use recomp-ui.

Either way the ROM is checked against the digests above before anything boots
— a dump that could not have produced this build is refused at the door rather
than mis-executing ten frames in.

## Layout

| Path | What lives there |
|---|---|
| `recomp/` | Analysis input: `bank*.cfg`, `symbols.toml`, generated `funcs.h` |
| `rom_identity.txt` | ROM digests — read by the build, `tools/regen.sh` and CI |
| `src/` | Host code you own: `main.c`, `game_rtl.c` |
| `src/gen/` | Generated C. Never committed — regenerate locally |
| `snesrecomp/` | Framework submodule (owns `lib/recomp-net`, `lib/retcomm-rbengine`) |
| `tools/` | `regen.sh` — the ROM → C pipeline; `widescreen/`, `playtest/`, `route/` — headless test tools |
| `scripts/` | `package_release.sh` — player-facing zip |
| `framework_pins.txt` | Exact framework commits this project was scaffolded against |

## Porting from here

The scaffold stops where the game-specific work starts. In rough order:

1. **Make it boot.** `src/game_rtl.c` holds the frame driver. It starts on
   the framework's beam-aligned driver (`snesrecomp/runner/src/beam_frame_driver.h`):
   one frame per PPU field, interrupts taken where the beam latches them,
   the field rasterized from the raster journal. A title whose main loop it
   does not fit replaces those calls with its own driver.
2. **Name things.** Add entries to `recomp/symbols.toml` as you identify
   routines, then re-run `tools/regen.sh`. Set `emit = true` to promote one
   into ahead-of-time analysis; leave it false to keep it interpreted.
   Regen synchronizes the marked blocks in each bank cfg, creating missing
   configs. Only proven variants become AOT code. See `recomp/README.md`.
3. **Resolve dispatch misses.** After every run, deal with unresolved
   indirect targets before anything else — they are the reason a port
   diverges, and they are cheap to fix early.
4. **Never synthesise a result** to get past uncovered code, and never edit
   `src/gen/` by hand. Fix the config or the framework and regenerate.

## Multiplayer

Single player.

## License

This project's own source is under the license in `LICENSE`. The framework
carries its own terms — see `snesrecomp/LICENSE` and
`snesrecomp/THIRD_PARTY_ATTRIBUTION.md`. Neither covers the game data, which
is not distributed here.
