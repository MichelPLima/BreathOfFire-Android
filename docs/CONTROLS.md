# Controls

Every setting here is in the Companion launcher, and most are also in the in-game settings (Esc). You never
need to edit an ini file.

## Controllers

The game uses SDL3, which reads XInput pads (Xbox and most PC pads), DirectInput and HID gamepads, PlayStation
and Switch pads, and Steam Input's virtual pads. You can plug a pad in or switch it on while the game or the
launcher is open.

The launcher's **Controllers** page lists the pads it sees and lets you test and rebind them. It reads them
through `SDL3.dll` beside the game, which is built from the same SDL3 as the game, so it sees what the game
sees. A pad that SDL has no button map for still plays in the game, but the Controllers page does not list it
yet.

**Handhelds (ROG Ally, Legion Go, Steam Deck on Windows):** the built-in controls are a pad only in the
handheld's gamepad mode. On the ROG Ally, set Armoury Crate's control mode to **Gamepad**. In **Desktop** mode
the controls act as a mouse and keyboard, and no program sees a controller.

## Confirm button

The game confirms with SNES **A** and cancels with SNES **B**. By default, SNES A is the right face button and
SNES B is the bottom one. That is where a Super Nintendo or Switch pad prints A and B.

| Confirm button | Confirms | Cancels / runs | For |
|---|---|---|---|
| **B (Nintendo layout)**, the default and the original | right button | bottom button | Nintendo-style pads |
| **A (Xbox layout)** | bottom button (A on an Xbox pad) | right button (B) | Xbox-style pads |

The choice is in the launcher (Game: **Confirm button**) and the in-game settings (**CONFIRM BUTTON**). It
applies at once.

It swaps whatever you set for SNES A and SNES B on the Controllers page, and the page keeps the setup you made.
It applies everywhere SNES A and B count: the game's menus and dialogue, the Field Guide, the stats page and
the in-game settings with their jukebox. The prompts on those panels name the SNES button. With the layout that
matches your pad, that is the letter printed on the button. The keyboard is not affected.

## Party rotate

With **Party rotate** set to **Rotate buttons**, R3 and L3 (the stick clicks) rotate the front row on the
field. On the keyboard, E and Q do the same. You can rebind them on the launcher's Controllers page (Party
rotate) and under Keyboard. They work whether player 1 is set to the keyboard or to a controller.
