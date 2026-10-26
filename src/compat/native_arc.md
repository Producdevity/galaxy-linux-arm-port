# Native RVL ARC/U8 boundary

`petari_native_arc` implements the C SDK ARC API over bounded original U8 bytes
(magic 0x55aa382d). It compiles the adapted pinned Petari ArcResourceAccessor,
ResourceAccessor and LinkList sources. The original RVL SDK arc.c, with its
32-bit pointer casts and native wire overlays, is excluded from this target.

## Bounds and ownership

ARCInitHandleBounded(data, size, handle) validates the complete U8 header, FST,
strings, directory tree and member extents. The legacy ARCInitHandle uses only
patch 0029's exact mounted-resource or live allocation-base resolver; unknown inputs
fail before header access. U8 has no whole-archive size field from which an
arbitrary input pointer could safely acquire a bound.

The handle stores a validated source span and decoded scalar offsets/counts.
Every 12-byte FST record is read explicitly in big-endian order; raw bytes are
never overlaid with native structs. Validation is performed once. Subsequent
operations reconstruct a bounded view from that layout and decode needed
records. Handle initialization, reinitialization and destruction own no payload
or persistent metadata allocations. Path formatting can use temporary strings.

Source storage is borrowed and must remain live and immutable for all handles,
file descriptors, directory iterators and returned member/name views. Closing
file/directory descriptors only clears those descriptors. Reinitialization or
accessor reattachment invalidates prior descriptors; callers quiesce uses
before changing source/handle lifetime. There is no registry or ownership
transfer. Handles are initialized through ARCInitHandle before use; an empty
zero-initialized handle fails safely. Failed reinitialization clears validity.

The original void* payload API is retained, but returned members are immutable
original-endian spans, including interior pointers into caller-owned storage.
They are not copies or native BRLYT/BRLAN/TPL/BWAV/BRFNT objects. The unsized
resource resolver intentionally rejects such interior pointers, even when the
whole U8 source is a game allocation. Consumers must retain the returned length
and pass it to their bounded native readers. The parallel 0031 font patch owns
the actual TextBox fallback change from GetResource('font', name, nullptr) to
capturing the length and calling bounded ResFont::SetResource.

## SDK and accessor behavior

Lookup preserves ASCII case folding, root-reset slash behavior (including a
repeated slash between components), dot/parent traversal and root parent clamp.
File open rejects directories and invalid indices. Directory iteration visits
direct children, skips child subtrees, and honors the SDK's special dot-entry
skip. Current-directory formatting keeps its trailing slash and always bounds
and terminates nonempty output buffers. Closed/invalid descriptors fail; failed
opens and end-of-directory clear their result fields.

The explicit nw4r Attach(data, size, root) validates the directory and rejects
roots too long for its 127-byte field rather than truncating. The original
no-size overload uses the same exact-span resolver. Constructors begin empty;
a failed repeated attachment leaves no old archive masquerading as valid.
GetResource returns the exact member length, clears size on failure, and restores
the exact starting current directory for both typed and recursive name lookup.
FontRefLink/GetFont ownership and lookup are unchanged.

Limits are 32 MiB per source, 65,536 entries, 64 directory levels, 255 bytes per name
and 4096 bytes per lookup path. These are corruption/work bounds, not a mod
compatibility promise. The pinned original U8 corpus contains four archives:
SpeakerSe.arc is 59,424 bytes / 6 entries; each regional HomeButton.arc is 432,160
bytes / 111 entries. No data files are committed.

## Caller and proof boundary

IsbnManager::create uses ArcResourceAccessor::Attach(buffer,"./") and then
GetResource before Layout::Build. That attachment/lookup sequence is exercised
with the real accessor; the layout build and graphics path are not linked or
claimed. Actual nw4r layout, material and animation consumers still need native
payload decoders before these original bytes can be used by them. Separately,
Game/System/LayoutHolder's RARC resource-size native overlay remains outside
this U8 boundary.

Host ASan/UBSan tests cover the actual C API and C ABI, real nw4r accessor,
unaligned original storage, failure/reset states, borrowed lifetime, exact
member bounds, directory semantics, input immutability and malformed tree/
name/offset/count/depth limits. The four original U8 archives are checked with
actual ARC/accessor calls for 339 entries and 320 files. AArch64 compile/link is a
CPU compatibility check, not a graphics, boot, device-memory or frame-rate claim.
