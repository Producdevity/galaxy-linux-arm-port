# Runtime texture ownership

Native JUTTexture capture allocations retain a GX source lease for exactly the
pixel payload. The 32-byte runtime header stays native metadata; pixel bytes are
canonical GX tile data. Native metadata flags start defined, and dimensions are
validated before allocating.

Standalone disc BTIs loaded through MR::loadTexFromArc receive owned native
headers with unchanged canonical image/palette bytes. Physical image/mipmap and
palette extents are checked before copying; unknown pointers are rejected.
Each call creates a disposer anchor in the current consumer heap, with host-owned
payload and exact image/palette GX registrations. The source archive may already
be sealed; it supplies immutable bytes and owns no new allocations. Heap clearing
releases the payload and leases.
Palettes receive zero-filled backing for the default SDK TLUT region capacity,
while preserving every declared entry. No file/address cache is retained.
All 221 original ObjectData BTIs pass actual SDK binding and candidate texture
decoding on host sanitizers and SP. This does not prove original-Wii CMPR pixels.

The storage is a game-heap JKRDisposer, so ordinary texture destruction and heap
disposal both unregister its lease before releasing image bytes. GX registrations
receive fresh monotonic tokens when addresses are reused; decoded immutable
snapshots own their pixels independently. Shared storage and its control block
use the same game heap as the image. Consumers cannot outlive that heap.

GX registry/decoder/startup-list allocations use HostAllocationScope so persistent
platform bookkeeping does not point into scene heaps. It changes standard-new
routing without changing the current game heap, and restores the prior routing
on return. Explicit JKR allocations retain their normal ownership semantics.

Tests exercise the actual JUTTexture constructor/SDK binding and RGB565 decoder,
repeated address reuse, stale tokens, snapshot retention and heap freeAll. These
do not establish framebuffer-copy effects or complete-game texture correctness.
