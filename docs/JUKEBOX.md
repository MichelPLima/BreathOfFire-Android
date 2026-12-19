# Jukebox

Every song in the game can be played without playing the game: from the
in-game settings menu (Esc), and from the Companion Launcher through the
`--jukebox` mode below. The music is made on the player's machine from the
player's own ROM. Nothing of the game's audio is shipped, committed or cached:
no recordings, no SPC files, no copy of the sound driver.

## How it works

The game's sound program runs on a second, private SPC700 and S-DSP
(`src/bof_jukebox.c`). It is loaded exactly the way the game loads its own
sound chip: the jukebox is a C port of the game's upload routine (`$0A:DCFC`),
reading the same upload table at `$91:8000` in the ROM:

| Table entry | What it is | Loaded at |
|---|---|---|
| 0 | the sound driver (sent through the IPL boot ROM) | `$02C0`, `$0D10` |
| 1 | the common sound-effect set | `$1620` |
| 2 | the instrument samples | `$2800` |
| song + 1 | a song's sequence data (songs `$10`–`$44`) | `$0D20` |

Songs and sound effects are then started with the game's own commands
(port 0: `$FA` to upload a song, `$01`–`$0F` and above for sound effects), as
the game's command sender at `$00:8463` does. Before each song the jukebox
plays song `$30` (silence) for a moment, as the game does at power-on: it sets
the master volume and echo that several songs rely on.

The game's own sound chip is never touched: in the menu the game is frozen and
its chip keeps its state; the jukebox's chip is separate and is created the
first time a song is picked.

Loop points are not guessed from the audio. Each song's first track ends in a
jump back to its loop point (`16 hi lo 17` in the sequence data); the jukebox
reads the driver's track pointer and counts a loop each time it takes that
jump. Nine songs never loop and play once: the six short jingles and three
long story songs (`$1F`, `$2C`, `$44`). Song `$3D` is eight empty tracks and is
not listed; `$30` is the silence above and is not listed.

A music pack (MSU-1, see MUSIC.md) does not change the jukebox: it always plays
the original music.

## In the game: Settings → Jukebox

Esc opens the settings menu; **JUKEBOX** is the last row of the game section.
The page lists every song by where it plays. **A** plays a song,
**STOP** stops it, **AFTER A SONG** chooses **IN ORDER**, **REPEAT ONE** or
**SHUFFLE** (In order and Shuffle play a looping song twice, then fade and move
on). **NOW PLAYING** shows the song and the time. **B** goes back; leaving the
page stops the music. The game stays frozen the whole time and its own music
carries on where it was when the menu closes.

The page is not a setting (nothing is saved), so it has no launcher row; the
launcher has its own jukebox (below).

## For the launcher: `--jukebox`

```
BreathOfFireSNESRecomp.exe --jukebox [list | <track> | all] [--rom <file>] [--rate <hz>] [--loops <n>] [--seconds <s>]
```

Without `--rom` the game uses the ROM it was last started with (`rom.cfg`,
the cache, or the usual file name beside the exe). No window opens and no
sound is played.

**Output** is raw signed 16-bit little-endian stereo PCM on stdout, 32000 Hz
unless `rate` (or `--rate`) asks for another rate. The sound chip's own rate is
about 32040 Hz; the jukebox labels it 32000 (0.1 % slow, as most SPC players
do). The game renders as far ahead as the pipe lets it: the reader sets the
pace.

**`--jukebox list`** prints the track list, one JSON object a line, and exits:

```
{"track":16,"name":"World map I","once":false}
```

`once: true` marks a song that plays once and ends by itself.

**`--jukebox` with no track** (the launcher's mode, one process per track)
reads commands on stdin, one per line:

| Command | Meaning |
|---|---|
| `rate <hz>` | output rate (8000–192000); send before `play` |
| `play <track>` | start a track (16–68, as listed) |
| `stop` | silence, keep running |
| `sfx <id>` | play a sound effect (decimal id, 1–239) |
| `quit`, or end of stdin | exit 0 |

A looping track plays until `quit`; the launcher fades it. Events are JSON
lines on stderr:

| Event | When |
|---|---|
| `{"loop":16,"n":1}` | the track jumped back to its loop point for the n-th time |
| `{"ended":49}` | a play-once track finished (or, with `--jukebox <track>`, the track's loops and fade are done); the process then exits 0 |

**`--jukebox <track>` or `all`** (files and tests) plays without stdin and
exits: `--loops n` loops or `--seconds s`, whichever comes first (2 loops
when neither is given), then a two-second fade; a play-once song ends by itself. `all` plays every listed track in order.

**Exit codes:** 0 finished; 1 bad arguments or unknown track; 2 the ROM is
missing, unreadable or not the Breath of Fire (USA) ROM (the reason is on
stderr).

This matches the Companion kit's `IJukeboxGame` protocol (`rate`, `play`,
`quit`; loop and ended events; one process per track; 32000 Hz, 2 channels,
2 loops). The kit release this project builds against (0.12.1) does not have
`IJukeboxGame` yet; the adapter implements it when the kit ships it.

## Launcher sounds: `--render-ui-sounds`

```
BreathOfFireSNESRecomp.exe --render-ui-sounds <folder> [--rom <file>]
```

writes the game's menu sounds as 16-bit stereo 44.1 kHz WAVs: `move.wav`
(sound `$01`, the cursor), `accept.wav` (`$02`) and `back.wav` (`$03`),
trimmed to the sound with a 10 ms fade. The launcher (`launcher/UiSoundsArt.cs`)
runs it once per data folder into `<data>/breath-of-fire/sfx/` and uses the
files as its cursor, confirm and back sounds; if it fails, the kit's own sounds
play and it is not tried again until the ROM changes.

## How it was checked (2026-12-19)

- **Same music as the game.** The game's own playback was captured
  (`--capture-wav`) and compared with the jukebox's render of the same song in
  4-second windows, fitting the capture's small rate drift per window:
  title (`$32`) r = 0.994–0.9997, world map (`$10`) 0.990–0.9995, battle
  (`$13`) 0.985–0.997 (the battle capture's cursor sounds excluded).
- **Loops.** World map I, 3 loops: three loop events, and the audio repeats
  every 49.15 s (autocorrelation 0.9995). Every listed song was rendered for one
  loop: each looping song reported its loop, each play-once song ended, none
  clipped.
- **Names.** The places come from the game: every door destination was visited
  from an early save with a test teleport (`BOF_TP_LIST`) while logging the song
  each map starts (`BOF_SOUND_LOG`); the title from power-on and the victory
  fanfare from a won battle. Songs no door plays (story scenes, later world maps
  and battles) are named from the scenes in the game's code that start them.
- **The menu.** Driven headlessly (`SNESRECOMP_SETTINGS_SCRIPT`): two songs
  played for 49 s, 0 underrun frames. 10 s after the menu closed, the game's
  WRAM, VRAM, CGRAM and OAM were identical to a run that opened the menu
  without the jukebox, and so was its sound RAM. Resumed from both end states,
  the game plays the same music (r = 0.99995), shifted by a few hundredths of a
  second; a run whose stream only played silence, with no private chip at all,
  shifts by the same kind of amount, so the shift comes from the host's
  menu-audio switch, not from the jukebox. (`--capture-wav` runs do not pull
  host streams in the menu, so they cannot show this.)
- **The protocol.** `rate 48000` + `play 19` then `quit`; a jingle ending with
  `ended` and exit 0; end of stdin exits 0; a wrong ROM exits 2.
