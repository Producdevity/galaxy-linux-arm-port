# On-device game preparation

`galaxy-setup GAMEFILES_DIR PORT_DIR [MANIFEST]` turns the user's own disc image
into the runtime's data contract: `gamedata/sys/fst.bin`, the `gamedata/files/`
tree exactly as the FST lists it, and the three `embedded/` assets carved from
`main.dol`. It accepts exactly one `.rvz` or `.wia` image in `GAMEFILES_DIR`;
ISO, WBFS, CISO and GCZ are named in the error instead of being guessed at. An
error for a missing image names the folder and one file in it, because users
see it on the device and can't check anything else.

`galaxy-prepare` passes the port's own `gamefiles`. When that has no image it
tries the same folder on muOS's other cards and under `ROMS/Ports`: PortMaster
installs to the second card when there is one, while the frontend shows both
cards' ports as a single list. The launcher only reaches this step when its own
folder has no prepared data, so prepared data in one of those folders means it
started another copy of the port, and the error says where each one is.

WIA/RVZ follow Dolphin's `docs/WiaAndRvz.md`. Header, disc and partition-table
SHA-1s are checked, and `wia_file_size` must equal the file size, so a truncated
copy fails before extraction. Wii partition data is stored decrypted, so no Wii
key is involved. Groups may be stored or Zstandard-compressed; hash exception
lists are skipped; RVZ packing regenerates padding with the lagged Fibonacci
generator from the seed and the offset within the 32 KiB sector. WIA images
compressed with bzip2, LZMA or PURGE are rejected.

The DATA partition is found through the disc partition table at 0x40000 and its
header's data offset, then matched to the image's partition data entry. The
partition's game ID must be RMGE01 or RMGP01, disc 0, and its `main.dol` must match
that disc's SHA-1 in Petari's config, checked before anything is written. Another
revision is therefore refused by its executable, and the error names the ID,
revision and digest found. The FST is parsed by the runtime's `assets::DiscTable`,
so setup and game agree on names, sizes and offsets. The asset spans and digests
come from `tools/extract_embedded_assets.py --emit-header` at build time. Petari
places the three assets at the same addresses on both discs.

With a manifest (`tools/assets/RMGE01-rev0-gamedata.sha1`, SHA-1 per gamedata
path), every written file of the USA disc must match and none may be missing. No
manifest exists for RMGP01, so a PAL disc rests on the image's own hashes and
its `main.dol`. Output is written
under `PORT_DIR/.setup-work`, synced, then renamed over `gamedata` and
`embedded`; `gamedata/.prepared` names the disc, marks completion and makes reruns
exit at once.
Progress and errors are single stdout lines (`ERROR: ...`, exit status 1), as
PortMaster's patcher shows them.

Host tests cover SHA-1 vectors, generator skipping, and a synthetic RVZ with a
partition table, raw partition header, exception lists, a packed padding run,
files crossing groups, manifest mismatch, a damaged header, both game IDs, a
rejected one and the image search. The real USA RVZ extracted byte-identical to the reference tree
(2,372 files). No real PAL image has been read.
Zstandard decoding uses the pinned `third_party/zstd` (v1.5.6, BSD-3-Clause)
decompressor, linked statically because some firmware ships no libzstd.

On an RG35XX-SP (muOS 2601.0) the frontend-launched port ran setup through
PortMaster's patcher UI: 2,371 files (3,228 MiB) prepared and matched in about six
minutes. The game then booted to the title screen from the prepared data, and the
next launch skipped the patcher.
