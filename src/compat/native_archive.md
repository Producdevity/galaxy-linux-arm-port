# Native RARC contract

The pinned Petari `JKRArchive`, `JKRFileLoader` and `JKRArcFinder` implementations
provide lookup, volume, reference and iteration behavior. Patch 0029 fixes their
native integer declarations and bounds. `native_archive.cpp` supplies the
platform-specific `JKRMemArchive` implementation; the original memory archive
translation unit is excluded from this target.

## Storage and lifetime

A bounded `mountFixed(data, size, BREAK_0)` borrows its input. The caller must keep
the entire input span live and immutable until the archive is unmounted. It does
not make another complete archive copy. `BREAK_1` additionally requires the exact
base of a live JKRExpHeap allocation, transfers that allocation on successful
mount, and releases it at unmount. A failed mount never takes input ownership.
A resource already owned by another mounted archive cannot transfer ownership.

The legacy no-size overload accepts only an exact mounted resource start or an
exact used-list allocation base. It does not read arbitrary pointers, inspect
header sizes to invent bounds, or trust a forged heap header before an interior
pointer. Static embedded data needs an explicit length; root integration must
pass the verified ErrorMessageArchive extent through the game loading APIs.
Nested mounts borrow their parent's mutable resource snapshot, which must remain
unchanged and live until the child is unmounted. Heap teardown and unmount must
be quiescent with respect to users. Callers serialize current-directory changes
and resource removal against resource use.

RARC's 20-byte wire file record contains a four-byte cache placeholder. It never
becomes a native object. Header, info, directories and file entries are decoded
into separate metadata on the archive's selected game heap; temporary parser
containers and decompression buffers use bounded host storage, independently of
the loader's current heap. The placeholder is
ignored. Native file entries have a real pointer field and ordinary native
integer fields. A `ByteView` is explicitly nonowning. `RarcView` uses that view;
existing `Bytes` and `RarcArchive(Bytes)` retain their original ownership contract.

`getResource` lazily copies only the requested member into a 32-byte-aligned
mutable allocation on the archive's heap. File ID, index, path, type and name
lookups share that cache. Original archive bytes remain unchanged. These bytes
are still the original file encoding; this bridge does not make BRFNT/J3D/BCSV
or other payload structures native. Their consumers need bounded native readers.

`original_archive_resource` returns a bounded immutable view of one uncompressed
member without populating the mutable cache. Missing, compressed and non-MEM
sources fail. The mounted archive and its source must outlive the view; this
API does not register its pointer as a persistent mutable resource.

`materialize_archive_resources` fills all non-directory cache entries on a
mounted native MEM archive. It is idempotent and preserves raw member encoding,
mutable ownership and immutable source bytes. Call it while the selected heap
has space; it is not transactional on allocation failure. Audio initialization
uses it for chord, music-effect and remix archives before JAU assigns the
remaining parent audio storage to its section heap. Later lookups then need no
parent allocation. `materialize_heap_archive_resources` prepares only archives
owned directly by the selected heap; stationed heaps use it before trimming.
The SP startup added 6,728 and 77,336 bytes to those two caches, fixing the later
ObjNameTable read without increasing arena limits. Other archives stay lazy.

`removeResource` and `removeResourceAll` free the bridge's member copies;
`detachResource` transfers a member copy to the caller, who must eventually free
it. A later lookup creates a fresh copy. This is deliberate native ownership,
beyond the original MEM implementation's inline-cache invalidation.

## Compression and supported operations

`getResSize` reports the serialized member extent. A compressed `getResource`
still returns compressed bytes. `getExpandedResSize` reports bounded Yaz0 header
size, or UINT32_MAX for an unknown pointer, unsupported format or invalid header;
it is not the extent of the pointer returned by `getResource`.

`readResource` always reads the immutable source and performs bounded Yaz0
decoding when required, independently of cache mutation or lookup order. This
makes its behavior stable: the original MEM implementation could copy compressed
cache bytes after `getResource` while decoding them before that call. The actual
`JASResArcLoader` read caller and `MR::decompressFileFromArchive` static decoder
caller were audited. Unsupported compression returns failure; it never silently
copies compressed data as a decoded result. Yay0 is not implemented.

Disc `MOUNT_MODE_MEM` reads one original FST file through the native DVD service,
optionally expands outer Yaz0, and owns the resulting aligned archive allocation.
Repeated disc mounts on the same heap share the archive's reference count.
Memory identity uses the full pointer separately from the signed FST entry ID.
ARAM, DVD-streaming and COMP mount modes fail. In particular, AudSystem's Seq
archive uses DVD mode and remains a future audio integration gate. No fake ARAM
or whole-disc RAM image is provided.

The named 32 MiB source/decoded-member limit is a corruption bound for pinned
RMGE01. The original corpus maximum decoded archive is 3,089,920 bytes. Larger
inputs or declared outputs fail rather than truncate; this is not a mod support
promise. `nw4r::lyt::ArcResourceAccessor` uses the distinct SDK ARC/U8 format
(magic 0x55aa382d), not RARC, and is outside this bridge.

## Evidence boundary

Tests execute the adapted Petari archive, finder, volume/refcount and real
ArchiveHolderArchiveEntry code with bounded fixtures. They cover source
immutability, mutable cache isolation/alignment, sparse IDs, hash collisions,
current-directory/type lookup, invalid paths, raw/expanded sizes, nested borrows,
owned input, detached lifetime, allocation failure and exact heap restoration.
The original corpus command checks every mounted member's original bytes and
ID, and reports source, metadata, cache and observed game-heap residency.
These CPU tests and the AArch64 build do not prove game boot, font/resource
consumers, device RAM acceptance, frame pacing or gameplay.
