# Native layouts

BRLYT/BRLAN/TPL readers produce bounded native metadata while preserving the
original resource bytes. Decoded layout/animation metadata uses host storage
owned by its consumer, so parsing never allocates in an already-trimmed resource
heap. Layouts retain borrowed TPL spans; their archive must
outlive the layout. Initial and attached animation texture spans share canonical
GX registrations across draws and across layouts using the same resource.

A game-heap disposer owns the layout's lease set; bookkeeping uses host storage.
Build allocates the disposer before the owner heap is trimmed. Draw does not
allocate source bookkeeping in that sealed game heap.
Each draw retains the current set before releasing superseded leases. Last-owner
release removes the registry/cache entry, and later allocations receive fresh
tokens. Captured packets continue to own decoded pixels independently. No stale
address is recycled into a live display list.

The original strap layout passes repeated draws with a token budget that fits
only its initial source set, plus repeated scene-heap disposal on host/SP. Font
sheet ownership is covered by the native font integration; dynamically replaced
render targets remain separate integration work.
