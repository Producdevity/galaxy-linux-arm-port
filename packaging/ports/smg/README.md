## Notes

Thanks to [SMGCommunity](https://github.com/SMGCommunity/Petari) and everyone who
worked on Petari, the Super Mario Galaxy decompilation this port is built on. The
game draws through [Starlet](https://github.com/Producdevity/starlet) (GPL-3.0).

This port isn't made or supported by SMGCommunity or the Petari project. Report
problems as a [GitHub issue](https://github.com/Producdevity/galaxy-linux-arm-port/issues/new/choose)
and attach `smg/log.txt` from the run where it happened.

## Installation

1. Dump your own Super Mario Galaxy disc (USA revision 0, `RMGE01`, or Europe,
   `RMGP01`) with CleanRip and convert it to RVZ in Dolphin (right-click the game,
   Convert File, format RVZ). ISO and WBFS dumps convert the same way.
2. Copy the `.rvz` into `smg/gamefiles/`. On muOS the `smg` folder is
   `ports/smg` at the top of the card that PortMaster installed to.
3. Launch Super Mario Galaxy. The first launch prepares the game files, which
   takes a few minutes and about 3.5 GB of free space. You can delete the disc
   image afterwards.

Saves are kept in `smg/saves`. The first launch after an install or update builds
the game's shaders behind a progress bar; sharing
`smg/shadercache/programs.list` helps the next release prepare them for everyone.

## Controls

| Button | Wii control |
|--|--|
| A / R1 | A |
| B / R2 | B (R2 with a right stick) |
| X | Spin (shake the Remote) |
| Y | C (camera behind Mario) |
| L1 | Z |
| L2 | Slow pointer |
| Start | + |
| Select | Center the pointer; hold to speed up or skip a cutscene |
| Guide (Menu) | Settings menu and performance overlay; its Game page has the HOME menu and the options below |
| Left stick | Nunchuk stick |
| Right stick, or R2 + D-Pad | Pointer |
| D-Pad | Remote D-Pad (camera) |
| Start + Select | Quit |

On devices without analog sticks the D-Pad moves Mario and L2 + D-Pad controls the
camera. Without a right stick, R2 only turns the D-Pad into the pointer, and on menu
screens the D-Pad moves the pointer by itself. On menu screens the left stick also
moves the pointer. The Star Ball and the Ray steer with the stick.

To remap, edit `smg/saves/options.txt` (created on the first start) and remove the
`#` in front of a line, for example `jump=b` and `star_bit=a`. To exchange R1 with
R2 or L1 with L2, add `swap_r=1` or `swap_l=1` to `smg/saves/settings.txt`.

The settings menu's Game page also has:

- **Right stick**: Pointer, or Camera to turn the camera with it. Hold R2 to move the pointer.
- **Invert camera X**: the right stick turns the camera the other way.
- **Invert aiming Y**: the left stick looks the other way up and down in first person.

## Display and options

Wide screens get the game's widescreen mode and others 4:3, with black bars where
the shape differs. Set `display=fill`, `display=4:3`, `display=16:9` or a shape
such as `display=3:2` in `smg/saves/options.txt` to choose.

Press Start during play and choose Options for Star Bit Reach, Pointer Speed and
Language: English, Spanish and French, plus German and Italian on the European disc.

## Compile

Source and build instructions: [galaxy-linux-arm-port](https://github.com/Producdevity/galaxy-linux-arm-port) (GPL-3.0).
