# Native JKR expandable heaps

`petari_native_heap` compiles the patched Petari `JKRHeap.cpp`, `JKRExpHeap.cpp`,
`JKRDisposer.cpp` and `JSUList.cpp`. The original head/tail selection, split,
coalescing and resize algorithms execute directly. Heap-related overrides are
moved from `Game/System/Overwrite.cpp` into their owning heap source files.
No allocator implementation from another port is used.

Native headers contain pointers, so blocks need eight-byte alignment and occupy
24 bytes on the supported 64-bit targets. Address calculations use `uintptr_t`;
root/child reservations use rounded `sizeof(JKRExpHeap)`. Allocation sizes remain
32-bit and are limited to INT32_MAX because existing size queries return s32.
Sizes and split positions round to the native block alignment. Positive/negative
power-of-two alignments select the original head/tail direction; invalid alignment
and overflowing sizes fail. The native `getMaxFreeBlock` contract returns the
largest free block's payload address, allowing `getMaxAllocatableSize` to account
for alignment without assuming a 16-byte header.

## Bootstrap and lifetime

The owner supplies storage with `configure_heap_arena(storage, size)` before
`JKRExpHeap::createRoot`. Bootstrap aligns the usable range to 32 bytes and does
not allocate a registry or invent console physical memory addresses. Storage is
caller-owned and must outlive the root. Root construction, child-tree changes,
external arena registration, and heap destruction require quiesced users.
Destroy the root before releasing its backing storage. Child heaps and their
registered disposers are destroyed before their parent storage is reclaimed;
external child backing storage remains the caller's responsibility.

Native `sCurrentHeap` is thread-local. A newly created host thread starts with no
current heap and no allocation scope; worker setup must select its heap explicitly.
`sSystemHeap` and the heap tree remain process-wide. Concurrent allocation/free and
disposer registration use per-heap recursive mutexes. Before destroying a heap,
finish all scopes/users and clear any manually selected thread-current pointers;
only the destroying thread's current pointer can be repaired automatically.

## C++ allocation ownership

Ordinary global operators are in the separate **opt-in** OBJECT target
`petari_scoped_new`. Link it into an executable that needs Petari `new`/`delete`.
Outside `HeapAllocationScope`, ordinary allocation uses the host allocator. Inside
an explicit scope it uses the selected current heap, with no host fallback on
failure. Nested scopes restore the previous heap and routing state. Delete uses
the stable root/child arena tree to route allocations by ownership, independent
of the current scope. This includes external child arenas even when their storage
is outside their logical parent's range. The owner must not destroy an arena while
allocations/users that still need it remain live.

Ordinary, array, sized-delete, aligned C++17 and nothrow forms are supplied.
Throwing forms call the current new-handler or throw `std::bad_alloc`; nothrow
forms return null. Each standard allocation attempt suppresses the legacy heap
error callback on that thread, and restores it before invoking the new-handler
or returning to the constructor. Raw and custom JKR allocation retain their
configured error callback, including when called from a new-handler.
Existing custom heap/alignment `new` overloads retain nullable
allocation via explicit `noexcept`: `JKRDvdArchive::open` and `JKRArchive::mount`
rely on that contract. Matching placement deletes reclaim storage when a
constructor throws. Custom aligned overloads preserve type alignment even when
an explicit legacy alignment is smaller. Without `petari_scoped_new`, callers
using the core library must explicitly destroy/free custom heap allocations;
ordinary host delete cannot reclaim arena storage.

## Mutex and verification boundary

Native OSMutex uses a real POSIX recursive mutex with lock, unlock, try-lock and
destruction. The original non-owner unlock behavior is retained. This adapter
does not implement console scheduler priority inheritance, thread-exit mutex
recovery, condition variables or the wider OS threading API.

Tests execute randomized allocation/free/resize with live payload canaries and a
complete arena-partition check, head/tail alignment, coalescing/exhaustion,
nested/external heaps, disposer recursion, concurrent allocation, scope ownership,
constructor failure, over-alignment, OOM and overflow. ASan+UBSan and optimized
host runs pass; the allocator/concurrency test also passes ThreadSanitizer. Both
test executables also pass on the H700 muOS target after hash-verified deployment. Solid/unit heaps, whole-game allocation routing,
workload performance and device memory pressure remain separate verification.

Primary contracts: [POSIX mutex locking](https://pubs.opengroup.org/onlinepubs/9799919799/functions/pthread_mutex_lock.html),
[C++ allocation functions](https://eel.is/c++draft/new.delete), and
[new-expression failure/cleanup](https://eel.is/c++draft/expr.new).

Native mutex ownership and memory-operation cancellation boundaries are provided
by the [thread seam](../platform/threads.md). Heap/pool cleanup completes before
a pending cooperative cancellation can be delivered.
