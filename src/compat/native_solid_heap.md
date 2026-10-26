# Native solid heaps

Patch 0039 adapts pinned Petari JKRSolidHeap.cpp; the game's no-op individual free
moves from Overwrite.cpp into that same translation unit. This is the original
head/tail bump-allocation policy, not an expandable-heap substitute. Scene/audio
users reclaim allocations together through freeTail, freeAll or destruction.

Creation reserves the native object size, validates parent capacity before pointer
arithmetic, and returns its exact backing allocation to the parent on destruction.
Size/alignment calculations reject signed overflow, INT_MIN and non-power-of-two
alignment. Both allocation directions check padding before subtraction. Native
allocations have pointer alignment at minimum; standard/custom new retain the
existing stronger alignment rules in native_heap. Errors preserve heap state and
follow the existing native error-handler policy outside its mutex.

Individual allocations and size queries serialize with the existing recursive
heap mutex. Heap-tree changes, reset and destruction require quiescent users and
one owner, as with native expandable heaps. Tail rewind destroys registered tail
disposers; freeAll destroys child heaps and remaining disposers before reclaiming
storage. Borrowed resources, fonts, draw snapshots and workers must have released
all references first; resetting a heap does not cancel those users automatically.

There are no per-allocation headers or added allocation registry. Individual size
queries/resizing remain unsupported. Loaders must propagate actual resource spans
when mounting an allocation from a solid heap; guessing length from its pointer
or enclosing heap would be invalid. The forthcoming game-loader integration is
responsible for that propagation and archive-before-backing teardown.

Host ASan/UBSan and H700 tests exercise mixed head/tail alignment, retained data,
overlap bounds, rewind/disposer ordering, nested expandable heaps, ordinary new
and failure handling. Independent TSan tests cover 4,096 concurrent allocations and
620 boundary cases through alignment 2^30. These prove allocation contracts, not
whole-game RAM usage or safe teardown of every scene subsystem.
