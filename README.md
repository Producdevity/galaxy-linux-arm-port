# Galaxy Linux ARM

Super Mario Galaxy running natively on Linux ARM handhelds through
[PortMaster](https://portmaster.games). The game code is
[Petari](https://github.com/SMGCommunity/Petari), SMGCommunity's decompilation.
This repository adds the graphics, audio, input, disc and save code. Much of that
comes from [Starlet](https://github.com/Producdevity/starlet).

<p align="center"><img src="packaging/ports/smg/screenshot.jpg" alt="Super Mario Galaxy running on a handheld" width="480"></p>

You need your own copy of the game: USA revision 0 (`RMGE01`) or Europe
(`RMGP01`), as an RVZ image. Install steps and controls are in the
[package README](packaging/ports/smg/README.md).

This is an unofficial fan project, not affiliated with Nintendo, SMGCommunity
or the Petari project. Petari's contributors don't support this port; report
problems as a [GitHub issue](https://github.com/Producdevity/galaxy-linux-arm-port/issues/new/choose)
here.

## Status

Playable on Allwinner H700 and Rockchip RK3326, RK3566 and RK3568 handhelds
under muOS, KNULLI, spruce, AmberELEC, dArkOS and ROCKNIX. Game logic runs at
60 Hz. In scenes that are too heavy to draw every frame, the game keeps its
speed and draws every second, third or fourth frame. Wide screens get the
game's widescreen mode, others 4:3.

## Layout

- `third_party/petari`: the pinned decompilation, never edited.
- `patches/petari`: the patches, applied to a generated copy at build time.
- `third_party/starlet`: Starlet, the GameCube and Wii layer. It draws the game
  and reads the disc. `-DGALAXY_STARLET_DIR=/path` builds against another
  checkout.
- `third_party/sbc-port-overlay`: the [settings menu and performance
  overlay](https://github.com/Producdevity/sbc-port-overlay).
- `src/graphics`, `src/platform`, `src/compat`, `src/assets`, `src/setup`: the
  port's services. They build against the Wii SDK, JSystem and nw4r headers
  only.
- `src/game`: port code that needs Galaxy's own classes (fatal screen, HOME
  menu, file loading, collision, star pointer, audio resources).
- `src/application`: the executable.
- `packaging/ports/smg`: the PortMaster launcher and package files.
- `tools/package-portmaster.sh`: builds the PortMaster zip.

The `source_layers` test fails if a service layer includes game code.

The docs describe the [compatibility layer](docs/compatibility-layer.md), the
[platform services](docs/platform-services.md),
[assets and graphics](docs/assets-and-graphics.md) and
[updating Petari](docs/updating-petari.md).

## Build

### Host tests

You need CMake 3.24+, Ninja, Python 3.9+, Git and a C++17 compiler.

```sh
git submodule update --init --recursive
cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

The build checks the Petari revision and downloads nothing.

### Handheld

The cross build needs an aarch64 sysroot with SDL2 and GLES 3 headers, Clang
and LLD. Release builds use LTO, which needs LLD from the same LLVM release as
Clang. With a different linker CMake warns and links without LTO.

```sh
cmake -S . -B build/aarch64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux.cmake \
    -DGALAXY_SYSROOT=/path/to/aarch64/sysroot -DGALAXY_CLANG=clang -DGALAXY_CLANGXX=clang++ \
    -DGALAXY_LLD=/path/to/ld.lld \
    -DGALAXY_GLES=ON -DGALAXY_SDL_AUDIO=ON -DGALAXY_SDL_INPUT=ON
cmake --build build/aarch64 --target galaxy galaxy-setup
```

`galaxy` is the game. `galaxy-setup` extracts the disc into `gamedata/` and
`embedded/`. It identifies the disc by its `main.dol` and checks the USA disc's
files against `tools/assets/RMGE01-rev0-gamedata.sha1`.

### Profile-guided optimization

Release builds pass `-DGALAXY_PROFILE_USE=/path/to/galaxy.profdata`, a profile
from an instrumented (`-fprofile-generate`) run of the same sources.

### Shader list

The package ships `packaging/ports/smg/smg/programs.list`, the shader programs
built on first launch. Every install records the programs it builds in
`smg/shadercache/programs.list`. To add programs from players' lists:

```sh
build/host/galaxy_merge_program_lists packaging/ports/smg/smg/programs.list programs.list...
```

It skips entries this build can't use and keeps the existing order.

## Package

```sh
tools/package-portmaster.sh build/aarch64 build/portmaster
```

`build/portmaster/smg.zip` installs like any PortMaster port.
`build/portmaster/smg` is the same package in the folder layout of PortMaster's
repository.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

GPL-3.0, see [LICENSE](LICENSE). Petari is CC0-1.0, Starlet is GPL-3.0 and
sbc-port-overlay is MIT. Details are in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
