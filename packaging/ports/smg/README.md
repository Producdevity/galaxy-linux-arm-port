## Notes

Thanks to [SMGCommunity](https://github.com/SMGCommunity/Petari) and everyone who
worked on Petari, the Super Mario Galaxy decompilation this port is built on. The
game is drawn by [Starlet](https://github.com/Producdevity/starlet) (GPL-3.0).

This is an unofficial fan project, not affiliated with Nintendo, SMGCommunity or the
Petari project, and they don't support it. Report problems as a
[GitHub issue](https://github.com/Producdevity/galaxy-linux-arm-port/issues/new/choose)
and attach `smg/log.txt` from the run where it happened.

The port needs OpenGL ES 3.1 and glibc 2.27 or newer.

## Installation

1. Dump your own Super Mario Galaxy disc (USA revision 0, `RMGE01`, or Europe,
   `RMGP01`) with CleanRip and convert it to RVZ in Dolphin (right-click the game,
   Convert File, format RVZ). ISO and WBFS dumps convert the same way.
2. Copy the `.rvz` into `smg/gamefiles`. On muOS the `smg` folder is `ports/smg` at
   the top of the card that PortMaster installed to.
3. Launch Super Mario Galaxy. The first launch prepares the game files, which takes 5
   to 15 minutes and about 3.5 GB of free space. You can delete the disc image
   afterwards.

The first launch after an install or update also builds the game's shaders, with a
progress bar. If you attach `smg/shadercache/programs.list` to an issue, the next
release can prepare the shaders you ran into for everyone.

## Saves

Saves are in `smg/saves`.

## Controls

| Button | Wii control |
|--|--|
| A / R1 | A |
| B / R2 | B (R2 with a right stick) |
| X | Spin (shake the Remote) |
| Y | C (camera behind Mario) |
| L1 | Z |
| L2 | Slow pointer |
| D-Pad | Remote D-Pad (camera) |
| Left stick | Nunchuk stick |
| Right stick, or R2 + D-Pad | Pointer |
| Start | + |
| Select | Center the pointer; hold to speed up or skip a cutscene |
| Menu (Guide) | Settings menu and performance overlay; its Game page has the HOME menu and the options below |
| Start + Select | Quit |

On devices without analog sticks the D-Pad moves Mario and L2 + D-Pad controls the
camera. Without a right stick, R2 only turns the D-Pad into the pointer, and on menu
screens the D-Pad moves the pointer without R2.

The left stick also moves the pointer on menu screens. The Star Ball and the Ray steer
with the left stick.

The game rumbles if the firmware offers the handheld's motor to games.

## Options

The Game page of the settings menu has:

- **Right stick**: Pointer, or Camera to turn the camera with it. Hold R2 to move the pointer.
- **Invert camera X**: the right stick turns the camera the other way.
- **Invert aiming Y**: the left stick looks the other way up and down in first person.

Press Start during play and choose Options for Star Bit Reach, Pointer Speed and
Language: English, Spanish and French, plus German and Italian on the European disc.

`smg/saves/options.txt`, created on the first start, sets the buttons and the picture's
shape. Remove the `#` in front of a line to use it:

- Buttons, for example `jump=b` and `star_bit=a`.
- `display=fill`, `display=4:3`, `display=16:9` or a shape such as `display=3:2`. By
  default wide screens get the game's widescreen mode and others 4:3, with black bars
  where the shape differs.

To exchange R1 with R2 or L1 with L2, add `swap_r=1` or `swap_l=1` to
`smg/saves/settings.txt`.

## Second screen

On a handheld with two screens, the second screen shows the pause menu's status plates
and moves the pointer when you touch it.

## Compile

Source and build instructions:
[galaxy-linux-arm-port](https://github.com/Producdevity/galaxy-linux-arm-port) (GPL-3.0).
