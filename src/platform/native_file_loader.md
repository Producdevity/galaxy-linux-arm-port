# Native file loader contract

The game implementation is adapted from Petari
`470e9cea44760a6c70851207a13c5caa68c4db37`: `FileLoader`, `FileLoaderThread`,
`FileHolder`, and `ArchiveHolder`. The native changes replace the single-consumer
completion message with an interrupt-gate-protected predicate and thread-queue
broadcast. The existing native OS, DVD, FileRipper, heap, and RARC services execute
the work. No predecessor port implementation is used.

## Publication and lifetime

A loader owns 320 request slots and one 320-message worker queue. Each holder
retains the original 384-entry bound. The loader initializes its stationary-heap
metadata and holders before resuming its worker. Its operation mutex covers
validation, case-insensitive/FST identity deduplication, reservation, enqueue,
waits, and result capture. A rejected enqueue rolls back the unpublished entry
and slot. Nullable game-heap placement allocations are checked before use or
publication. Thread-wrapper construction checks native worker creation and rolls
back partial stack, thread-record and message storage, including cancellation of
a created worker that is still suspended. `isLoaded` preserves the original pending-reservation behavior; failed
entries report false, retain their error, and cannot retry until explicitly
removed. Names that cannot fit the original 128-byte request field are rejected.

The worker never acquires the loader operation mutex. It publishes request DONE
before entry completion and wakeup, with no later request/entry access. Multiple
receivers observe the same result or stored error. Receiver cancellation releases
the loader/holder locks and does not cancel accepted work. External cancellation
of the loader worker while it owns accepted work is outside this contract.

Clear, heap removal, and destruction drain every accepted request, including
requests following a failure. Clear and receive-all report the first error only
after the drain. Clear then recycles request slots but retains loaded resources.
Destruction requires stopped producers/users, drains without throwing for failed
loads, cancels/joins the idle worker through `OSThreadWrapper`, unmounts archives
in reverse creation order, and then releases owned file backing and metadata.
The stationary metadata heap must outlive the loader.

Holder array operations have their own mutexes. Returned file/archive pointers
are borrowed: users must be quiescent before removal or heap destruction. Raw
`findEntry`, request views, and public diagnostic fields also require quiescent
mutation. The pinned game has no external `getRequestFileInfoConst` or
`FileLoader::addRequest` call sites; mutable request reservation is now private.
An ordinary file removal rejects backing still mounted as an archive. Heap
removal unmounts matching archives before freeing matching file backing. The
inspected `StageFileLoader` nested archives share their parent's heap and are
created after the parent, so reverse teardown preserves that source lifetime.
Arbitrary cross-heap borrowed dependencies require callers to remove dependent
archives first; the loader does not invent a dependency registry.

## Byte extents and ownership

FileRipper's new output-size overloads report raw physical file length or the
Yaz0 declared decoded length only after successful completion. Raw 32-byte tail
padding is excluded. Failure resets the size to zero; successful empty input has
a nonnull output and zero extent. Existing FileRipper and decompression helper
signatures remain available. `FileHolder` records that exact extent, and the
worker mounts using the explicit-size `ArchiveHolder` API, including allocations
on `JKRSolidHeap`, whose individual allocation sizes are intentionally unknown.

A null caller destination transfers successfully loaded output to FileHolder.
A provided destination stays caller-owned on every outcome. Failed reads and
mounts free only worker-owned output and publish no partial resource. ArchiveHolder
borrows its source; an explicit zero span fails and cannot fall back to an
allocation envelope. Legacy source resolution remains limited to exact known
archive resources or supported allocations. Direct mounts reject conflicting
names and reuse an identical name/source/extent attachment.

The real `MR::decompressFileFromArchive` size overload propagates the same exact
extent to embedded-font and system/error message archive callers. Their existing
heap-backed source lifetime remains unchanged. The font fixture retains its
explicit throwing boundary for embedded decompression; the loader fixture tests
the actual size-returning FileUtil implementation on a solid heap.

## Verification boundary

`petari_native_file_loader_test` runs actual DVD → FileRipper → FileHolder →
ArchiveHolder calls. It covers concurrent duplicate publication and receivers,
broadcast waiters, jam ordering, bounded queue rollback, 320/384 capacity limits,
clear during accepted work, read/decode/mount failures, retained failure/no retry,
provided output ownership, cancellation, receiver/removal races, pending/failed
and idle teardown, partial allocation and native worker-creation refusal, nested
archive removal, stationary/current heap selection, scene heap pairs, and
solid-heap exact-size mounts.
Its optional corpus mode compares every non-directory member of original startup
archives against the bounded memory decoder. This establishes the loader seam;
it does not establish a complete game boot or rendering.
