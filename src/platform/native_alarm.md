# Native alarms

Semantics source: pinned Petari `470e9cea44760a6c70851207a13c5caa68c4db37`,
`src/RVL_SDK/os/OSAlarm.c`. Actual callers are MainLoopFramework's stack-allocated
GPU timeout, SpkSpeakerCtrl's periodic update, and RVLFaceLib's asynchronous CRC
and NAND retry callbacks. No derivative port implementation is used.

Bootstrap starts the service after the native clock. A host-owned pthread with
a 1 MiB stack handles at most 128 pending alarms; fixed bookkeeping does not
allocate per alarm or use game heaps. Shutdown stops producers first, clears
pending handlers, and joins before alarm storage or callback resources expire.
Startup and shutdown require callers outside native critical sections.

One-shot deadlines use native Wii ticks. Negative delays are already due.
Periodic deadlines retain their original start alignment and skip elapsed
periods. Equal deadlines retain insertion order, including periodic reinsertion.
A one-shot clears its handler before dispatch; periodic alarms are reinserted
before dispatch, matching the SDK. Rearming a pending alarm requires cancellation.
Invalid handlers, nonpositive periods, overflow and capacity exhaustion fail
explicitly. Cancellation is idempotent. Tags and user data retain native pointers.

All public mutations acquire the native interrupt gate before the service mutex.
The worker waits without that gate, then acquires both locks and reselects the
current queue head. It retains no alarm pointer across gate acquisition. The
service mutex is released before callback execution; the interrupt gate and a
scheduler scope remain held. Thus a foreign cancel cannot return while a callback
uses its alarm. Callbacks can cancel/rearm themselves and other alarms. After a
callback returns, the worker never dereferences its borrowed alarm pointer.

Callbacks must not block, release the native scheduler scope, or perform GLES
work. They receive null OSContext: the inspected callers ignore that argument,
and this runtime cannot supply interrupted PPC registers. Native thread joins
and remote suspension now also reject gate-release paths with scheduling disabled.
MainLoopFramework's native GPU watchdog only sets an atomic abort request. The GX
owner checks it before/after its bounded driver wait and fails without publishing
completion. The alarm worker never executes GLES or mutates GX state.
Wii speaker transport, NAND, CRC resource ingestion and VI are separate work.

Tests cover ordering and queue changes, self rearm, delayed periodic callbacks,
foreign cancellation/shutdown barriers, critical-section cancel/free, restart,
and explicit invalid-contract failures. These establish timer and lifetime
behavior, not audio cadence, GPU recovery or real-time scheduling guarantees.
