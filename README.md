# Galaxy Linux ARM

A native Linux ARM port of Super Mario Galaxy for handhelds that run
[PortMaster](https://portmaster.games). The game itself is
[Petari](https://github.com/SMGCommunity/Petari), SMGCommunity's decompilation;
this project supplies the platform underneath it: graphics, audio, input, disc
and save services. Petari keeps its CC0 license and upstream credits. This
project is not affiliated with Nintendo.

No game data is distributed. You need your own copy of Super Mario Galaxy (USA,
revision 0, game ID RMGE01, or Europe, game ID RMGP01) as an RVZ or WIA disc image.
The European disc has not been tested on a real dump yet. The port prepares the
game files from it on the device the first time it runs.

## Status

The game runs from the frontend on an RG35XX-SP (muOS) and a Miyoo Flip
(spruce), with 60 Hz game logic, every second frame drawn, and the original
640x456 framebuffer shown at 4:3. It is experimental. Known gaps:

- Sound is stereo only: the port reports the console's stereo sound mode, and
  the DSP has no surround mixing.
- Only RVZ and WIA disc images are accepted.

## Source layout

- `third_party/petari`: the pinned decompilation, never edited.
- `third_party/starlet`: Starlet, the GameCube and Wii compatibility layer the port
  draws with (its GX command core and OpenGL ES renderer) and prepares the game
  files with (its disc module). Starlet is its own repository, pinned here as a
  submodule (`git submodule update --init --recursive`); to build against another
  Starlet checkout, pass `-DGALAXY_STARLET_DIR` with its path.
- `patches/petari`: the patch series applied to a generated copy at build time.
- `src/graphics`, `src/platform`, `src/compat`, `src/assets`, `src/setup`: the
  port's services, built against the Wii SDK, JSystem and nw4r headers only.
  `src/graphics` connects the game's SDK GX code to Starlet.
- `src/game`: port code that needs Galaxy's own classes, such as the fatal
  screen, the HOME menu, the file ripper, collision, the star pointer and the
  game's audio resources. The directory names the dependency; the namespaces
  name the service.
- `src/application`: the Galaxy executable.

The `source_layers` test fails when a service layer includes Galaxy's code or
the game layer.

## Build and test on the host

Requirements: CMake 3.24+, Ninja, Python 3.9+, Git and a C++17 compiler.

```sh
git submodule update --init --recursive
cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

The build verifies the Petari revision and applies the compatibility patches in
`patches/petari` to a generated build tree; the submodule stays pristine. There
is no download during configuration and no fallback to original PowerPC objects.
See [upstream maintenance](docs/upstream.md).

## Build for a handheld

The cross build needs an aarch64 sysroot with SDL2 and GLES 3 development files,
Clang and LLD. Release builds use link-time optimization, which needs an LLD
from the same LLVM release as Clang; with another linker CMake warns and links
without it.

```sh
cmake -S . -B build/aarch64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux.cmake \
    -DGALAXY_SYSROOT=/path/to/aarch64/sysroot -DGALAXY_CLANG=clang -DGALAXY_CLANGXX=clang++ \
    -DGALAXY_LLD=/path/to/ld.lld \
    -DGALAXY_GLES=ON -DGALAXY_SDL_AUDIO=ON -DGALAXY_SDL_INPUT=ON
cmake --build build/aarch64 --target galaxy galaxy-setup
tools/package-portmaster.sh build/aarch64 build/portmaster
```

`-DGALAXY_PROFILE_USE=/path/to/galaxy.profdata` applies a Clang profile from an
instrumented (`-fprofile-generate`) run of the same sources; code the profile
did not reach is optimized as usual.

`build/portmaster/smg` is the port folder in the layout PortMaster's
repository uses, and `build/portmaster/smg.zip` installs like a PortMaster
release. `galaxy` is the game; `galaxy-setup` turns the disc image into
`gamedata/` and `embedded/` and checks every file against
`tools/assets/RMGE01-rev0-gamedata.sha1`.

The package ships `packaging/ports/smg/smg/programs.list`, the shader programs
the game builds on its first launch. Players' games record every program they
build in `smg/shadercache/programs.list`; add the programs from such files with
the host tool built next to the tests:

```sh
build/host/galaxy_merge_program_lists packaging/ports/smg/smg/programs.list programs.list...
```

It counts programs by the shaders they generate, skips entries this build
cannot plan, and keeps the existing entries in order.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## Licenses

This project is licensed under the GNU General Public License v3.0; see
[LICENSE](LICENSE). Petari is CC0-1.0, Starlet is GPL-3.0, and the Zstandard
decoder Starlet links is BSD-licensed; see
[third-party notices](THIRD_PARTY_NOTICES.md).

Validation history is in [validation status](docs/validation.md).
