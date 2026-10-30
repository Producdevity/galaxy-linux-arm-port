# Native named task execution

Patch 0024 retains Petari's two background workers and main-thread dispatcher.
A producer reserves a worker before publishing a task. Completion state is written
before its message is published; the waiter then consumes and destroys the task
exactly once. Polling, worker identity and ownership share the native OS gate.

The existing 256-holder capacity defines a typed pool of native-sized records.
Cloned functors use a reserved 32 KiB child heap, created before the parent is
trimmed. Late task submissions never allocate directly in the sealed parent. Worker stack/queue storage
and callback allocations use the stationed heap through OSThreadWrapper.
FunctorBase has a virtual destructor; there is no original vtable or serialized
functor compatibility requirement in this native build.

Completion identity is name plus submitting OSThread. This allows two workers to
submit the same main-thread callback name without consuming each other's result.
Background names remain globally unique until consumed for named worker lookup.
Unknown polling returns false; missing/duplicate waits and saturation fail
explicitly. There is no extra backlog; main-thread callbacks run only in update or,
when they opt in, during the retrace wait.

Main-owner submissions execute inline; other callers use the existing 64-message
queue. Each update executes one callback on its owning thread. Patch 0177 lets a
submission opt into idle time: while the owner waits for a retrace it also runs
the queue head if that callback opted in, never reordering past one that did not.
Model creation, direct animation and material display-list preparation opt in.
On the console those ran on the loading thread while the main thread idled; here
they need the GX owner, and one callback per frame left the loader waiting for
most of a stage load. Original main-thread callbacks keep their update slot. A queued callback
retains the submitter's current heap and restores the main thread's heap after
execution; it must not allocate scene resources from the small system heap.
The submitting heap remains live through completion. Native OS priority
changes remain unsupported; correctness does not rely on priority preemption.

The idle owner destroys the executor after external producers/waiters quiesce.
Destruction stops submissions, cancels owned workers, reclaims task functors, then
releases descriptors and the child heap. A worker reaching submission during shutdown self-cancels
before acquiring a new record. Callback targets, arguments, names and both heaps
must outlive the task or quiescent executor teardown. Long callbacks still require
cooperative native cancellation checkpoints.

Tests use the actual executor, functors, OS and heaps. They cover repeated reuse,
worker reservation, same-name main dispatch with reversed wait order, all 64 main
slots and 256 records, scene-style suspend/resume, shutdown races and exact heap
restoration, including submission after parent-heap trimming and the exact Mii-sized allocation from a
scene heap while the main thread owns a smaller system heap. Host sanitizers and H700 execution establish these contracts; they
do not establish full-game concurrency or boot.
