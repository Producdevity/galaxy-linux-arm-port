# On-device game preparation

`galaxy-setup GAMEFILES_DIR PORT_DIR [MANIFEST]` turns the user's own disc image
into the runtime's data contract: `gamedata/sys/fst.bin`, the `gamedata/files/`
tree exactly as the FST lists it, and the three `embedded/` assets carved from
`main.dol`. It accepts exactly one `.rvz` or `.wia` image in `GAMEFILES_DIR`;
ISO, GCM, NKit, CISO, GCZ, WBFS, WDF and TGC images are named in the error
instead of being guessed at. An error for a missing image names the folder and
one file in it, because users see it on the device and can't check anything
else.

`galaxy-prepare` passes the port's own `gamefiles`. When that has no image it
tries the same folder on muOS's other cards and under `ROMS/Ports`: PortMaster
installs to the second card when there is one, while the frontend shows both
cards' ports as a single list. The launcher only reaches this step when its own
folder has no prepared data, so prepared data in one of those folders means it
started another copy of the port, and the error says where each one is.

Starlet's `starlet::disc` (`src/disc/disc.md` in the Starlet tree) does the
disc work: the image search, WIA/RVZ reading with Zstandard, finding the DATA
partition, identifying the disc, FST checks, extraction, the free-space check,
manifest checks and the atomic install with its marker. Zstandard is the
decoder Starlet links statically from its pinned `third_party/zstd`.

`prepare.cpp` holds what is Galaxy's own:

- `supported_game()` names the game "Super Mario Galaxy (USA or Europe)" and
  accepts RMGE01 and RMGP01, disc 1 revision 0, each with the `main.dol` SHA-1
  from Petari's config. The disc header and `main.dol` are checked before
  anything is written, and the error names the ID, revision and digest found.
- `setup_options()` extracts `sys/fst.bin` as the only system file and runs a
  hook that writes `embedded/`: the spans of the matched disc, found through
  the `main.dol` section table. The spans and digests come from
  `tools/extract_embedded_assets.py --emit-header` at build time. Petari places
  the three assets at the same addresses on both discs.
- `image_formats` is RVZ and WIA, since a Wii ISO keeps the game partition
  encrypted.

With a manifest (`tools/assets/RMGE01-rev0-gamedata.sha1`, SHA-1 per gamedata
path), every written file of the USA disc must match and none may be missing.
No manifest exists for RMGP01, so a PAL disc rests on the image's own hashes and
its `main.dol`. Output is written under `PORT_DIR/.setup-work`, synced, then
renamed over `embedded` and `gamedata`. `gamedata/.prepared` holds
`RMGE01 revision 0, setup 1` or `RMGP01 revision 0, setup 1` and a newline: it
names the disc, marks completion, makes reruns exit at once, and is what the
launcher checks. Progress and errors are single stdout lines (`ERROR: ...`,
exit status 1), as PortMaster's patcher shows them.

`tests/setup` covers Galaxy's side: the image search with Galaxy's formats and
title, both discs' markers, and installs of synthetic RVZ images (unknown
`main.dol`, the USA disc with the FST as the only system file and the carved
spans, a manifest mismatch that keeps the prepared data, the PAL disc without a
manifest, and a rejected disc). Starlet's `tests/disc` covers image formats,
hashes, the FST and the install steps.

The real USA RVZ extracted byte-identical to the reference tree (2,372 files).
After setup moved to Starlet, the same RVZ produced the same `gamedata/` and
`embedded/` file lists and SHA-1s as the earlier Galaxy-only setup. No PAL dump
has been read yet.

On an RG35XX-SP (muOS 2601.0) the frontend-launched port ran the Galaxy-only
setup through PortMaster's patcher UI: 2,371 files (3,228 MiB) prepared and
matched in about six minutes. The game then booted to the title screen from the
prepared data, and the next launch skipped the patcher.
