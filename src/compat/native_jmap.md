# Native map tables

Patch0030 keeps Petari's JMap lookup/iteration interface while decoding original
big-endian BCSV through `BcsvView`. The public `mData` is a native count/header
view, never an overlay on serialized bytes. Numeric reads preserve Petari's
signed-type restrictions, masks, shifts and word-sized boolean semantics.
Invalid indexes/types fail without changing the caller's output.

`attach(data, size)` borrows immutable storage until every attached/copying
JMapInfo is destroyed or replaced. The unsized overload accepts only an exact
live archive resource or JKR allocation through the archive resolver; it never
reads a header to invent a bound. Initialize the native heap and archive volume
list before using it. Failed attachment retains the previous table.

Metadata is shared by C++ copies and allocated in host storage, independently
of the resource heap's remaining space. JMapInfo participates in game-heap
disposal so scene clearing releases its metadata reference. Copy construction
registers the new wrapper with its own heap; assignment keeps the destination's
registration. An independent copy retains metadata until it is destroyed.
The borrowed source must remain live while any wrapper uses it. Equality
follows original source identity, including independently attached wrappers. `BcsvTable(Bytes)` still
owns its source and returns owning row slices; `BcsvView` is explicitly borrowed.

StageDataHolder now finds the owning stage by source identity in its original
five placement/start/general/child/path arrays, then searches child stages.
Its former 32-bit address envelope was invalid for separate native resource
allocations. Common/scenario wrappers alias the same archive resource cache.

Actual JMap getters/searches/copies and the archive-to-JMap path pass host
ASan/UBSan and original table-corpus tests. H700 fixtures pass; StageDataHolder
compiles on host/AArch64 and its caller mapping was reviewed. Full stage
placement, source/heap teardown and gameplay remain integration requirements.
