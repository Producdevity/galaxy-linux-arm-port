# Galaxy Linux ARM

An independently implemented Linux ARM platform layer for
[Petari](https://github.com/SMGCommunity/Petari), SMGCommunity's Super Mario Galaxy
decompilation. Petari supplies the game implementation and retains its CC0
license and upstream credits. This project is not affiliated with Nintendo.

Development is at the native-platform foundation stage. There is no playable
build yet. The initial target is a two-stick H700 handheld running muOS, with
original 640-wide rendering, 4:3 presentation and a 1 GB physical-memory limit.
Full-speed gameplay and other firmware support require device validation.

No game assets are distributed. Original user-supplied RMGE01 revision 0 data
will be required; earlier ports' converted data is not the input contract.

## Build the foundation tests

Requirements: CMake 3.24+, Ninja, Python 3.9+, Git and a C++17 compiler.

```sh
git submodule update --init
cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

The build verifies the Petari revision and applies the explicit compatibility
patch series to a generated build tree. The submodule remains pristine. There
is no automatic download during configuration and no fallback to original
PowerPC objects. See [upstream maintenance](docs/upstream.md).

The startup and remaining game sources also have explicit object-build targets:

```sh
cmake --build build/host --target petari_native_first_boot_objects
cmake --build build/host --target petari_native_game_objects
```

The second target currently exposes remaining compiler failures. These targets
retain real objects for integration; neither produces a game executable.

## Prepare embedded game data

After extracting your RMGE01 revision 0 disc, retain its `files/` and `sys/`
directories. Three resources also live inside `sys/main.dol`; extract them with:

```sh
python3 tools/extract_embedded_assets.py --dol /path/to/sys/main.dol --output /path/to/embedded
```

The tool verifies the original executable against Petari's pinned SHA-1 and
uses its symbol map. It preserves existing files and rejects conflicting
output. These extracted files are user-owned game data, not build inputs or
redistributable port files. This step does not produce a playable port.

Current proof and remaining requirements are recorded in [validation status](docs/validation.md).
