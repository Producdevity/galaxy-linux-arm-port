# Runtime texture ownership

Native JUTTexture capture allocations retain a GX source lease for exactly the
pixel payload. The 32-byte runtime header stays native metadata; pixel bytes are
canonical GX tile data. Native metadata flags start defined, and dimensions are
validated before allocating. Borrowed disc BTI/TIMG ingestion remains separate.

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
