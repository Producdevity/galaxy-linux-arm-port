# Native GD material lists

`petari_native_gd` builds Petari's GD state encoders and J3D material encoders.
The native buffer adapter retains their big-endian command format, bounded
patch offsets and 32-byte padding. Each thread has its own current-list slot;
list storage remains caller-owned. Invalid ranges abort before an out-of-bounds
write. Coherent host-memory publication replaces the console cache flush;
GPU uploads still occur through the renderer's submission path.

Vertex arrays and texture/TLUT pointers use the existing NativeGx source registry.
Owners must keep those registrations alive through list execution. Lists contain
32-bit resource tokens, never truncated native addresses. Raw-address entry points
accept existing canonical tokens. Executing a list reads current resource contents;
captured draw snapshots retain their own previous contents.

Host ASan/UBSan and H700 tests execute the actual C/C++ encoders through the GX
decoder, covering high texture-coordinate/NBT array indices, mutable vertices,
images and palettes, expired registrations, signed LOD bias, byte order, bounds
and thread-local list ownership. This verifies command ingestion; it does not
establish whole-model loading, GPU rendering or game bootstrap.
