# Native JAS audio pools

Patch `0014-native-audio-pool-layout.patch` adapts pinned Petari's fixed and
chunk pools. `petari_native_audio_pools` owns the extracted `JASMemPool.cpp`,
including the unique `JASDram`, `JASKernel::sSystemHeap` and system-heap getter
definitions. Remaining heap/ARAM setup stays in `JASHeapCtrl.cpp`.

Fixed pools retain bounded capacity, nullable allocation, LIFO reuse and the
original high-water meaning of `mUsedMemCount`. Native slot storage holds at
least one pointer and is aligned for both `max_align_t` and the pooled type.
A pool keeps one logical object size and alignment; incompatible growth,
nonpositive counts and size/count overflow leave it unchanged. Partial backing
allocation failure adds only successfully allocated slots. Allocation rejects
requests larger or more aligned than that pool can serve. No fallback allocation
is added. Existing custom JKR allocation error policy remains in effect.

Class `new` and sized `delete` take `size_t`. Allocation is `noexcept` so an
exhausted pool returns null without invoking a constructor. C++17 alignment-aware
allocation and matching aligned deletion cover over-aligned types, including
constructor exceptions. Every concrete pooled class found in pinned Petari uses
its own CRTP type; no observed subclass needs an oversized base-pool allocation.

Chunk pools derive from their selected threading policy. Their actual native
buffer address replaces the old 12-byte header assumption. Every bump allocation
is aligned to `max_align_t`; zero bytes consume one aligned slot. Oversized
requests and initial/growth OOM return null, preserving the existing chunk chain.
Returned chunks retain the original behavior: discard empty older chunks and
revive the empty head on demand. The destructor releases chunk backing storage.
Task-thread allocation uses the native message member offset and pointer size,
and bounds copied payloads before addition. This reduces the maximum inline
payload to the space actually available in a 1024-byte native command chunk.

Multithreaded fixed pools use a real recursive `OSMutex` per pool. Initialization,
allocation, return and count queries use that same lock. Chunk pools using
`ObjectLevelLockable` also lock public growth and permit nested allocation calls.
The mutex policy is noncopyable and destroys its native mutex. This replaces the
pool's interrupt exclusion mechanism; it does not implement Wii interrupt or
scheduler semantics. `InterruptsDisable` and `JASCriticalSection` are unchanged.

Pool destruction requires quiesced users with all slots returned. The backing
JKR heap must outlive the pool, including static class pools. As before, callers
must return each valid allocation exactly once; arbitrary/double frees are not
supported. Chunk storage supports fundamental alignment, not arbitrary
caller-selected over-alignment. Generic base APIs/fields remain upstream-visible;
multithreaded users must use the synchronized derived API. Pinned Petari contains
no external bypass of that API.

`petari_audio_pool_test` links the actual extracted Petari source and native JKR
heap. It exercises allocation/free/reuse/exhaustion, alignment, object lifetimes,
constructor exceptions, invalid native sizes, partial and initial OOM, chunk
reclamation, recursive locking and concurrent pool use. Actual native layouts
are exercised for JASChannel, JAIStream, JAISoundChild, AudSeStrategy, AudMe and
SpkSound. Other concrete classes still require complete audio integration.

`petari_audio_task_layout` compiles the actual task-thread translation unit. It
does not link or execute task scheduling, callbacks or audio. Host sanitizer and
optimized tests plus an AArch64 cross-build do not establish device/audio
behavior. The tested backing heap is native JKRExpHeap; native JKRSolidHeap,
ARAM and the complete audio initialization/lifetime sequence remain separate
integration work.

The integrated pool test also passes on the H700 muOS target after SHA-256
verification. This CPU-only test does not open audio or validate playback.

Patch `0019-native-audio-task-payload-sizes.patch` replaces fixed console byte
counts with the actual stream/wave payload sizes and allocates JKRThread message
arrays by native element type. Resource-load callback arguments retain pointer
width through the declaration, copied task and invocation. The actual dynamic
sequence caller is compiled to check that callback signature. These changes do
not alter fixed-width archive fields or packed integer command messages.

`petari_audio_task_payload_test` checks copied native fields, recursive
resubmission, pointer-sized queue storage and oversized allocation rejection.
The old console byte counts serve as negative controls. It passes under host
sanitizers and on H700; it does not execute the complete asynchronous scheduler.
