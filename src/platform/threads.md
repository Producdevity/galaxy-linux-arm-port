# Native thread contract

The native OS seam uses pthreads, bounded caller-owned message arrays, recursive
mutexes and a gate for participating OS critical sections. It supplies the
JKR/JAS queue and worker lifecycle APIs; it does not emulate hardware interrupt
masking, arbitrary preemption or the console's priority scheduler. Priority
changes return false. Callback services must establish their own thread ownership
and protect shared state; routing every callback to the game thread is unsafe.

An uncontended OS mutex lock or unlock does not take the gate. A contended locker
counts itself as a waiter before its last try under the gate, so an unlock that
sees no waiter skips the gate without losing a wake. Petari locks a global model
mutex around each model's animation, hundreds of times per frame.

Cancellation and remote suspension are cooperative at owned blocking waits,
yields and explicit checkpoints. `OSYieldThread` is only such a checkpoint:
ready guest threads already run on their own host threads, and a host
`sched_yield` handed the core to whatever else was runnable. On a Miyoo Flip
with two busy firmware processes, the game thread lost up to 18 ms per yield.

Cancellation waits for worker quiescence before returning, including logically
detached workers. A worker that cannot reach a safe point within five seconds
causes an explicit failure; live thread storage is never silently freed.
Cancel/join must have one owner. Stop producers before destroying queues, task
objects, callback state or backing heaps.

Allocation, deallocation and pool/disposer locking defer cancellation through
cleanup. Deferral is nested and ending it never throws. A pending request is
delivered at a later safe checkpoint or after the entry function returns. The
owner must release allocator locks needed by a target before waiting for its
cancellation; cancellation cannot safely interrupt a partially updated heap or
unwind through a noexcept destructor.

`JKRThread` captures the creator's current heap and honors an explicit
`setCurrentHeap` before resume. `OSThreadWrapper` uses its constructor-selected
heap. Both enter the native allocation scope before running game code. This is
an explicit native initialization policy, not a recovered console switch
callback. Heap selection changes require a stopped worker; the selected heap
must outlive its users.

Native pthread stacks are at least 1 MiB and are separate from the original
caller-owned stack buffers. Their actual resident use belongs in the eventual
whole-device memory measurement. `configure_thread_tick_frequency` must receive
the native clock service's frequency before timed waits. This module does not
provide that clock, alarms, DVD, DSP, audio or renderer callbacks.

The tests link real JKRThread, JASTaskThread, OSThreadWrapper, native heaps and
global allocation. They cover queue contention, join/detach/reuse, recursive
mutex ownership, contended mutex hand-off, cancellation through memory operations, selected/inherited
heap routing, and pending-suspension event ordering. The deliberate subprocess
abort checks rejection of an uncooperative worker. These tests do not establish
whole-game shutdown or the safety of every original game callback.
