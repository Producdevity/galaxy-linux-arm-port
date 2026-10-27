# Runtime texture ownership

Native JUTTexture capture allocations retain a GX source lease for exactly the
pixel payload. The 32-byte runtime header stays native metadata; pixel bytes are
canonical GX tile data. Native metadata flags start defined, and dimensions are
validated before allocating.

Resource holders normalize standalone BTIs once during registration. Texture
lookups, including MR::loadTexFromArc, return the retained native header.
Physical image/mipmap and palette extents are checked before copying; image and
palette bytes remain canonical. The explicit bounded loader uses its selected
heap, and the bounded-pointer overload uses the current consumer heap. Each
copy has a disposer anchor and exact GX registrations; the source archive may
already be sealed. Heap clearing releases the payload and leases.
Palettes receive zero-filled backing for the default SDK TLUT region capacity,
while preserving every declared entry. Copies follow their resource-holder or
consumer lifetime; no global file/address cache is retained.
All 221 original ObjectData BTIs pass actual SDK binding and candidate texture
decoding on host sanitizers and SP. This does not prove original-Wii CMPR pixels.

J3D header copies retain their 32-byte layout. Native copies encode image and
palette references as tagged monotonic GX tokens, since allocations can be more
than 4 GiB apart. All runtime readers resolve those references before accessing
pixels. The source resource retains ownership; copied headers do not extend its
lifetime. Retired tokens reject access. Actual SDK copy/bind tests cover all
221 original BTIs on host and SP, including distant allocations and palette data.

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
