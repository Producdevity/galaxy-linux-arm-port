# Native FileRipper

Primary game contract: Petari `470e9cea44760a6c70851207a13c5caa68c4db37`,
`src/Game/System/{FileRipper,FileLoaderThread,GameSystem}.cpp`,
`include/Game/System/FileRipper.hpp`, and `src/Game/Util/FileUtil.cpp`.
The shared bounded Yaz0 payload loop refactors this project's independent
`src/assets/yaz0.cpp`; token semantics also match the pinned FileRipper/JKR
implementations. No predecessor port code is used.

## Input, output and storage

`FileRipper::setup` owns one buffer on the selected JKR heap. Its size must be
at least 32 and a multiple of 32, within the native signed allocation limit.
The actual GameSystem call uses 128 KiB. Setup and shutdown require quiescent
callers, and the setup heap must remain live until shutdown. Repeated live
setup fails; shutdown is idempotent and releases the buffer/mutex. A mutex
serializes all loads using this storage. Calls before setup fail explicitly.

The native target excludes the original `src/Game/System/FileRipper.cpp` and
links `native_file_ripper.cpp`. The obsolete internal streaming declarations
are removed; the public four-byte `checkCompressed` precondition remains.
Native callers check available bytes before invoking it. Files shorter than
four bytes remain raw; a recognized Yaz0 header requires 16 physical bytes.
Yay0 decompression fails, while `decompress=false` copies either format raw.

A stream uses the actual opened `DVDFileInfo.length`, never aligned EOF padding,
as its input limit. Reads are sequential, bounded, priority 2, and must return
exactly the requested count. Failure returns immediately instead of retrying
forever. The raw output is rounded to 32 bytes and its tail is zeroed, preserving
the original allocation/content contract. Compressed output uses the big-endian
declared size. Zero-length output receives a distinct minimal heap allocation.
The native signed DVD offset/allocation limits are checked before conversion.
The optional output-size overload reports raw physical length or decoded length,
excluding raw tail padding; it resets the extent to zero on failure. Existing
signatures remain available.

The shared payload decoder writes directly into the final output, with bounded
input callbacks, checked back-reference distance, overlapping copies and final
run clipping. Only one output allocation and the setup buffer are needed; there
is no full compressed copy or second decoded copy. Header-only size checks and
bounded `decompress_yaz0_into` also serve ordinary memory callers.

A null destination allocates on the requested/current JKR heap. Direction 0
uses positive 64-byte alignment; other values retain the original negative
64-byte direction. FileLoaderThread's existing request-direction conversion
remains unchanged. Legacy nonnull destinations require an exact known native
allocation/resource extent. Unknown/interior pointers and zero extents fail.
The overload accepting an explicit capacity admits other caller-owned spans.
The caller keeps supplied storage and its source archive/cache live throughout
the call. Raw capacity includes the 32-byte tail. Failed caller-owned output may
contain a partial write but is never freed or returned as successful output.

The native archive resolver now distinguishes a found empty member from an
unknown pointer. A zero-length resource never falls through to its rounded
allocator capacity. Its public return type and nonempty behavior are unchanged.

## Errors and cancellation

RAII owns the DVD handle, destination when allocated, and setup-buffer lock.
Expected asset/I/O/capacity failures report and return null after cleanup.
Only AssetError is caught: native thread-exit/cancellation exceptions propagate.
Checkpoints run before refills, at approximately 64 KiB of decoded progress,
and before publication/error return. Cancellation is deferred only through
noexcept ownership cleanup; DVDReadPrio already protects its stack waiter until
the outstanding read has finished. Deferred cancellation can therefore wait
for that read, rather than freeing memory still used by the DVD worker.

`MR::decompressFileFromArchive` obtains a nonnegative serialized member size
before bounded header inspection. It calls the same native allocation/decoder
path, rejects unsupported or invalid compressed members, and releases failed
outputs. Short uncompressed members copy correctly. Its returned allocation
retains the original caller ownership and works with native `delete[]`.

## Verification and remaining gate

`petari_native_file_ripper_test` uses actual native DVD, heaps, FileRipper and
FileUtil code. It covers raw/empty/Yaz0 data, raw compressed copies, 32-byte and
128-KiB input boundaries, maximum-distance and overlapping long back-references,
truncated headers/tokens, invalid distances/sizes, unsupported Yay0, exact and
explicit destination capacities, empty archive resources, signed allocation
direction, heap restoration, four parallel callers, mutex-wait cancellation,
64-MiB decode cancellation, and I/O failure after destination allocation.
Archive/asset regressions accompany the shared decoder/resolver changes.

Optional corpus arguments compare actual FST/DVD loads with raw/memory-decoded
bytes, or `--corpus-reference FST FILES REFERENCES /paths...` compares external
reference files (path slashes replaced by underscores). Four original startup
archives were checked against outputs of the frozen pre-refactor asset binary:
Font.arc, Message.arc, ObjNameTable.arc and TitleLogo.arc. Input/output hashes
and oracle identity remain private evidence; no original assets are shipped.

Host ASan/UBSan and AArch64 compilation/linkage are required. The separate
[native loader contract](native_file_loader.md) covers synchronized completion,
multiple receivers, failure publication, and archive-before-backing teardown.
FileRipper setup/shutdown must surround quiesced loader users. These component
tests do not establish a complete game boot or rendering.
