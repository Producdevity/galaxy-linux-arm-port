# Native extracted-disc service

`start_native_dvd` mounts a caller-owned `DiscFilesystem` before `DVDInit`.
The filesystem and its decoded FST must outlive the service and its handles.
Bootstrap and shutdown require quiescent API callers; shutdown rejects outstanding
requests. The worker uses a 1 MiB host stack and no game-heap allocation scope.

File entry IDs and word-addressed `startAddr` retain their original meanings.
A native-only entry field identifies the extracted file; it is never serialized.
Reads require nonnegative sizes, four-byte-aligned offsets and the SDK's range
limit of at most 31 bytes past EOF. Extracted padding is zero-filled. Directory
lookup follows the pinned SDK's case-insensitive paths and root-reset slash
behavior. The current directory is root; no change-directory API is implemented.

There are 128 owned request records and one I/O worker. Priorities 0–3 select the
next queued request, FIFO within a priority; reads already running are not
preempted. Saturation, duplicate active commands and invalid read arguments return
failure to the producer. The eventual game workload must validate this capacity.
`DVDPause` stops admission to the worker, not an already running read.

Normal completions run on the service thread under the native OS critical gate.
Canceling a queued request invokes its callback on the canceling thread, as in
the pinned SDK. Callbacks may submit another read or close/free their command;
the service does not dereference it afterward. A cancellation callback cannot
restart the command being canceled. Callbacks must not block waiting for the DVD
worker. Synchronous reads defer cooperative thread cancellation until their
buffer and stack waiter are no longer referenced. Cancellation/close wait for
in-flight I/O and all earlier callback generations, including callbacks that
release the native gate while waiting for another resource; callers must quiesce other producers before close.
No file or callback may outlive its owning game heap.

Read errors return `-1`, set fatal status and make subsequent disc-health checks
report false. This backend has no physical disc changes, DMA cache invalidation,
raw partition reads, drive inquiries or hardware retry machinery. Unsupported
entry points remain unimplemented rather than reporting success.

Patch 0026 replaces JKRDvdFile's fixed Wii callback-owner offset with `userData`,
serializes file open/close and the shared list, defers cancellation through its
synchronous read, and destroys native mutexes after close. Its callback does not
acquire the file mutex held by the waiting reader.

Validation executes actual JKRDvdFile reads and destruction, priority/saturation,
queued cancellation, callback resubmission/freeing, concurrent cancel versus
callback, error propagation and repeated heap restoration. Host corpus mode
compares both edges of every original file with ordinary extracted-file reads.
These tests do not establish archive loading, game boot or sustained I/O latency.

Game callback consumers still need matching synchronization: reset completion
flags and THPSimplePlayerWrapper state are ordinary shared fields in Petari.
The callback-side gate alone does not make unsynchronized game-thread reads safe.
Those caller adaptations remain a runtime integration requirement.
