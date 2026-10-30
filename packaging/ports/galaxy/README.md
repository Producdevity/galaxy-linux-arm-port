## Notes

Thanks to [SMGCommunity](https://github.com/SMGCommunity/Petari) and everyone who
worked on Petari, the Super Mario Galaxy decompilation this port is built on.

No game data is included. You need your own copy of Super Mario Galaxy.

## Installation

1. Dump your Super Mario Galaxy disc (USA, revision 0, game ID `RMGE01`) with
   Dolphin and save it as RVZ. Dolphin can also convert an existing ISO or WBFS
   dump to RVZ.
2. Copy the `.rvz` file to `ports/galaxy/gamefiles/`.
3. Launch the port. The first launch prepares the game files on the device. It
   takes a few minutes and needs about 3.5 GB of free space. You can delete the
   disc image afterwards.

Saves are kept in `ports/galaxy/saves`.

## Controls

| Button | Wii control |
|--|--|
| A | A |
| B | B |
| X | 1 |
| Y | 2 |
| L1 | C |
| R1 | Z |
| Start | + |
| Select | − |
| Guide | HOME |
| Left stick / D-Pad | Nunchuk stick |
| Right stick | Pointer |
| R2 + D-Pad | Pointer |
| Start + Select | Quit |

Spinning (shaking the Remote) is not mapped yet, and the HOME menu can only
resume the game for now. Quit with Start + Select.

## Compile

```sh
git submodule update --init
cmake -S . -B build/aarch64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux.cmake \
    -DGALAXY_SYSROOT=/path/to/aarch64/sysroot -DGALAXY_CLANG=clang -DGALAXY_CLANGXX=clang++ \
    -DGALAXY_LLD=/path/to/ld.lld -DGALAXY_THP_HEADERS=/path/to/ffmpeg-4.4/include \
    -DGALAXY_GLES=ON -DGALAXY_SDL_AUDIO=ON -DGALAXY_SDL_INPUT=ON
cmake --build build/aarch64 --target galaxy galaxy-setup
tools/package-portmaster.sh build/aarch64 build/portmaster
```
