# Original asset readers

`galaxy_assets` reads original big-endian game bytes in C++17. It does not cook
native pointer images, mutate input records, retain absolute disk pointers, or
provide a cache. `Bytes` owns immutable storage; each subview shares that owner.
`Bytes::copy` copies caller memory. `data()`, `cstring()`, archive name accessors
and `BcsvTable::string_value()` return views valid while their backing `Bytes`
or reader remains alive. Returned file/row `Bytes` independently retain it.
Malformed ranges, arithmetic, records and strings throw `AssetError`.

`decompress_yaz0(source, max_output_size)` requires a caller limit before output
allocation. It accepts overlapping back-references, checks produced history,
and stops a final run at the advertised decoded size, matching JKR's bounded
decoder. The unused final control bits and outer padding are allowed.

`RarcArchive` validates header/table/string/data bounds and directory indices.
Its host metadata contains offsets, never the native cache slot stored in the
20-byte disk file record. `find(path)` starts at the root, folds ASCII query
letters like Petari's CArcName, and checks the stored hash and name. Stored names
and high-bit bytes remain unchanged. Explicit dot entries support traversal;
a root parent sentinel cannot be traversed. `file(index)` returns the stored
bytes, including compression where flagged; callers choose decoding explicitly.

`BcsvTable` decodes fixed 12-byte JMap field descriptors and typed row values.
Unsigned integer access applies the disk mask and shift. Signed access follows
Petari's stricter rules: full mask, zero shift, and LONG/SHORT/BYTE only. LONG_2
is an unsigned read. Floats retain IEEE single-precision bits. String offsets
are relative to the end of all rows; inline strings must terminate within their
row. Header counts and data offsets follow Petari's signed 32-bit contract.
Field names use the signed-char JGadget hash and first matching field behavior.

The read-only CLI is:

```
galaxy_asset_inspect inspect|validate auto|yaz0|rarc|bcsv PATH MAX_BYTES
```

`MAX_BYTES` limits input and decoded output individually. `auto` recognizes
Yaz0/RARC magic, and .bcsv/.tbl/.bcam extensions for magicless tables. Validation
covers the selected container's metadata and table strings; it does not recurse
through arbitrary RARC payloads. Inspection prints metadata without exporting
files. No original game bytes are included in this repository.

Sources: pristine Petari `470e9cea44760a6c70851207a13c5caa68c4db37`:
`JKRDecomp::decodeSZS`, `JKRArchive.hpp` disk record layouts,
`JKRMemArchive::open/fetchResource`, `JKRArchive::CArcName/findFsResource`,
`JMapInfo.hpp/.cpp`, `JGadget/hashcode.cpp`, and MSL `ctype.c` (negative
input bytes pass through tolower unchanged). Independent format descriptions
were checked against these contracts:
[RARC](https://www.lumasworkshop.com/wiki/RARC_(File_Format)).
CodeWarrior's signed-char default is documented in NXP's
[Power Architecture Build Tools Reference, page 61](https://www.nxp.com/docs/en/reference-manual/PA_Build_RM.pdf).
Tests assemble small independent disk fixtures and call these production
readers. Sanitizer tests cover truncation, arithmetic, history, types, strings,
endianness and owner lifetimes. They do not establish original-game-data,
Petari runtime integration, device gameplay or performance coverage.

## Original disc files

`galaxy_disc` reads Wii FST records explicitly as big-endian words and preserves
original entry numbers. File offsets become 64-bit byte offsets; no disk field
is interpreted as a native pointer. Directory extents, parent links, names and
case-insensitive sibling uniqueness are checked before lookup. Metadata is
bounded to 8 MiB input, 65,536 entries, 255-byte names and 63 nested directories.
Lookup follows pinned SDK case folding and slash/parent behavior.

`DiscFilesystem` opens an existing extraction using those canonical paths. It
checks regular-file type and the original size, and does not follow symlinks
below the selected root. `DiscFile` owns a descriptor and uses positional reads;
it remains valid after the filesystem object is destroyed. Reads permit the
SDK's aligned transfer tail of at most 31 bytes beyond EOF. That tail is zero
padding for extracted files, not a claim to reproduce physical disc gap bytes.
No game data is modified or copied into a full-disc memory image.

This supplies file data and stable IDs. DVD asynchronous command ownership,
callback ordering, cancellation and JKR loader integration remain separate.
The corpus test opens every FST file and reads its first/last bytes; it does not
prove every payload format or full-file content hash.
