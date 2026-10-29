# On-device game preparation

`galaxy-setup GAMEFILES_DIR PORT_DIR [MANIFEST]` turns the user's own disc image
into the runtime's data contract: `gamedata/sys/fst.bin`, the `gamedata/files/`
tree exactly as the FST lists it, and the three `embedded/` assets carved from
`main.dol`. It accepts exactly one `.rvz` or `.wia` image in `GAMEFILES_DIR`;
ISO, WBFS, CISO and GCZ are named in the error instead of being guessed at.

WIA/RVZ follow Dolphin's `docs/WiaAndRvz.md`. Header, disc and partition-table
SHA-1s are checked, and `wia_file_size` must equal the file size, so a truncated
copy fails before extraction. Wii partition data is stored decrypted, so no Wii
key is involved. Groups may be stored or Zstandard-compressed; hash exception
lists are skipped; RVZ packing regenerates padding with the lagged Fibonacci
generator from the seed and the offset within the 32 KiB sector. WIA images
compressed with bzip2, LZMA or PURGE are rejected.

The DATA partition is found through the disc partition table at 0x40000 and its
header's data offset, then matched to the image's partition data entry. The
partition's game ID must be RMGE01, disc 0, revision 0. The FST is parsed by the
runtime's `assets::DiscTable`, so setup and game agree on names, sizes and
offsets. `main.dol` must match the pinned SHA-1; the asset spans and that digest
come from `tools/extract_embedded_assets.py --emit-header` at build time.

With a manifest (`tools/assets/RMGE01-rev0-gamedata.sha1`, SHA-1 per gamedata
path), every written file must match and none may be missing. Output is written
under `PORT_DIR/.setup-work`, synced, then renamed over `gamedata` and
`embedded`; `gamedata/.prepared` marks completion and makes reruns exit at once.
Progress and errors are single stdout lines (`ERROR: ...`, exit status 1), as
PortMaster's patcher shows them.

Host tests cover SHA-1 vectors, generator skipping, and a synthetic RVZ with a
partition table, raw partition header, exception lists, a packed padding run,
files crossing groups, manifest mismatch and a damaged header. The real RVZ of
the supported disc extracted byte-identical to the reference tree (2,372 files).
Zstandard decoding uses the pinned `third_party/zstd` (v1.5.6, BSD-3-Clause)
decompressor, linked statically because some firmware ships no libzstd.

On an RG35XX-SP (muOS 2601.0) the frontend-launched port ran setup through
PortMaster's patcher UI: 2,371 files (3,228 MiB) prepared and matched in about six
minutes. The game then booted to the title screen from the prepared data, and the
next launch skipped the patcher.
