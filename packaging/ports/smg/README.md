## Notes

Thanks to [SMGCommunity](https://github.com/SMGCommunity/Petari) and everyone who
worked on Petari, the Super Mario Galaxy decompilation this port is built on.

No game data is included. You need your own copy of Super Mario Galaxy.

## Installation

1. Dump your own Super Mario Galaxy disc (USA, revision 0, game ID `RMGE01`, or
   Europe, game ID `RMGP01`; the European disc is new and still being tested)
   on a Wii with CleanRip, then convert the dump to RVZ in Dolphin (right-click
   the game, Convert File, format RVZ). Dolphin converts ISO and WBFS dumps the
   same way.
2. Install the port, then copy the `.rvz` file into `smg/gamefiles/`, after
   extracting it if it came in a `.zip` or `.7z`. The `smg` folder sits in your
   ports folder, next to the `Super Mario Galaxy.sh` launcher. On muOS it is
   `ports/smg` at the top of the card, while the launcher is in `ROMS/Ports`,
   and with two cards PortMaster uses the second one. Any filename works.
3. Launch Super Mario Galaxy from the Ports list. The first launch prepares the
   game files on the device. It takes a few minutes and needs about 3.5 GB of
   free space. You can delete the disc image afterwards.

Saves are kept in `smg/saves`.

The first launch, and the first after an update, builds the game's shaders before
the title screen, behind a progress bar, in about one to two minutes. They are kept
in `smg/shadercache`. Shaders still missing are built in the background; one still
missing after a few frames is built at once, so the first visit to a new area can
show an object a moment late or pause briefly. The list
of shaders your device has needed is `smg/shadercache/programs.list`; sharing it
helps the next release prepare them for everyone.

## Controls

| Button | Wii control |
|--|--|
| A / R1 | A |
| B / R2 | B (R2 once the right stick has been used) |
| X | Spin (shake the Remote) |
| Y | C (camera behind Mario) |
| L1 | Z |
| L2 | Slow pointer |
| Start | + |
| Select | Center the pointer; hold to speed up or skip a cutscene |
| Guide | HOME |
| Left stick | Nunchuk stick |
| Right stick, or R2 + D-Pad | Pointer |
| D-Pad | Remote D-Pad (camera) |
| Start + Select | Quit |

The Star Ball and the Ray, which you steer by tilting the Remote on a Wii, steer
with the stick.

Hold Select during a cutscene to play it faster, up to four times its speed as
far as the device keeps up. Holding Select for half a second during a movie, such
as the prologue, skips the movie.

The game's button prompts show these buttons instead of the Wii's.

On devices without analog sticks, such as the RG35XX SP, the D-Pad moves Mario and
L2 + D-Pad controls the camera.

On screens that stop Mario, such as the file select, the star select and the
pause menu, the left stick also moves the pointer, and so does the D-Pad on
devices without a right stick.

To exchange R1 with R2 or L1 with L2, add `swap_r=1` or `swap_l=1` as a line of
`smg/saves/settings.txt`.

To move controls to other buttons, edit `smg/saves/options.txt`, which the game
creates on its first start. Remove the `#` in front of a line to use it. To jump
with B and fire Star Bits with A:

```
jump=b
star_bit=a
```

The controls are `jump`, `star_bit`, `spin`, `camera` and `crouch`, each with one
or more of `a`, `b`, `x`, `y`, `l1`, `r1`, `l2` and `r2`. The button prompts
follow. Restart the game after editing.

Guide opens the HOME menu: move with the D-pad and choose Exit to quit, or press
Start + Select.

## Display

The game uses its own widescreen mode on wide screens (16:9, 16:10, 5:3) and
4:3 on the others (4:3, 3:2, 1:1), with black bars where the screen's shape
differs. The prologue and ending movies show in full, with bars above and below
on screens narrower than 16:9. To choose the shape, set `display=` in
`smg/saves/options.txt`:

- `display=fill` fits the game's widescreen mode to the screen. On a screen
  between 4:3 and 16:9, such as the RG34XX's 3:2, the view widens to the edges
  and menus and the HUD keep their shape, as on a 16:9 TV. 16:9 screens get the
  widescreen mode as it is, and 1:1 screens keep 4:3 with bars above and below.
- `display=4:3`, `display=16:9` or a shape between them, such as `display=3:2`,
  picks the shape directly.

## Options

Press Start during play and choose Options.

- Star Bit Reach sets how close the pointer must come to a Star Bit to collect
  it: one star is the original game, two to four stars reach further, and five
  stars collect every Star Bit on screen.
- Pointer Speed sets how fast the sticks and D-Pad move the pointer: three stars
  is the port's usual speed, fewer is slower and more is faster.
- Language switches to the next language, used from the next start. The USA
  disc has English, Spanish and French; the European disc also has its other
  languages.

On the Star Bit Reach and Pointer Speed pages, change the setting with left and
right, or point at a star and press A. The settings are kept in
`smg/saves/settings.txt`.

## Compile

```sh
git submodule update --init
cmake -S . -B build/aarch64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux.cmake \
    -DGALAXY_SYSROOT=/path/to/aarch64/sysroot -DGALAXY_CLANG=clang -DGALAXY_CLANGXX=clang++ \
    -DGALAXY_LLD=/path/to/ld.lld \
    -DGALAXY_GLES=ON -DGALAXY_SDL_AUDIO=ON -DGALAXY_SDL_INPUT=ON
cmake --build build/aarch64 --target galaxy galaxy-setup
tools/package-portmaster.sh build/aarch64 build/portmaster
```
