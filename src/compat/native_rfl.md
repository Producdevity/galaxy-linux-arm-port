# Native RFL startup

The target compiles Petari's 14 RFL C sources with explicit native adaptations.
Public model and middle-database structures share their internal layouts, so
pointer growth cannot overflow Wii-sized opaque buffers. Callback payloads retain
full pointers. Database clearing preserves its identifier without writing past
the caller's allocation.

Raw 74-byte profiles and 64-byte hidden profiles remain canonical byte records.
The adapter decodes and encodes their bitfields, UTF-16 names and creation IDs
explicitly; it never casts creation IDs to aligned native integers. Internal
profile structures use native fields. Original default-profile bytes stay intact.

Cached RFL bundles retain their original bytes. The bounded reader validates all
18 archive tables and record ranges. Shape copies convert counts, coordinates
and face transforms; texture copies convert metadata while preserving image
bytes. Primitive indices are bounded by their source arrays. The admitted
texture formats are the I4, IA4 and RGB5A3 formats present in the original bundle.

Initialization uses the existing native expandable heaps and isolated NAND
completion service. An absent private database follows Petari's missing-database
path; it does not create fake official profiles. Async status queries serialize
with completion callbacks. Callers retain the workspace and resource through
RFLExit. Write-safe NAND transactions and Wii system-database persistence are not
implemented; the uncached RFL file loader is not validated for native use.

Host sanitizer and SP checks cover six original default profiles, canonical
round trips, temporary IDs, all 472 original resource records, malformed ranges,
workspace canaries and repeated actual RFL startup/teardown. This establishes
cached initialization and data conversion. Face rendering, generated texture
copies and GPU source lifetimes remain separate validation work.

Each model retains 31 separately encoded GPU ranges, including native u16 vertex
arrays, canonical display lists, fixed images and expression buffers. Temporary
resource images retain only their pixel spans. RFLiFree releases temporary leases;
RFLExit and scene-heap disposal release all remaining owners. Host/SP tests cover
exact bytes, replacement and repeated disposal. The real SP run reaches GXCopyTex
with zero GX errors; it does not establish texture-copy or face-rendering fidelity.
