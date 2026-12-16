# Application icons

Original artwork for Breath of Fire Recomp, drawn in code by `tools/make_icons.py` (no game art or logos): a dragon's eye with a slit pupil, wreathed in flame, on a scaled medallion with a gold rim.

- `bof-game`: the game exe, embedded through `bof-game.rc`.
- `bof-launcher`: the same medallion with a gold play badge, for Breath of Fire Companion.

The PNG masters are 1024 px with transparency. Each ICO holds 16, 24, 32, 48, 64, 128 and 256 px variants. Regenerate with `python tools/make_icons.py assets/icons` (needs Pillow).
