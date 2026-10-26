# Native ARAM command path

Main-memory addresses and command callbacks retain `uintptr_t`; ARAM storage
addresses remain checked offsets in the registered secondary arena. The native
`startDMA` copies bytes through `ARStartDMA` before invoking the actual Petari
completion dispatcher. Its command mutex is initialized once as a native
recursive mutex before use; orderSync nests orderAsync and sync locks. Console address cutoffs no longer turn transfers into
successful no-ops. Callback, own-queue, external-queue and decompression-queue
handoffs retain the original dispatcher semantics.

The native Yaz0 slice reader validates a known source span, parses big-endian
fields and retains a 4 KiB history ring while skipping output. A reference into
a skipped prefix therefore remains valid without allocating the whole decoded
file. The SDK pointer-only entry requires an exact live archive resource or JKR
allocation; unknown/interior pointers fail. Explicit spans are available to
callers that own other storage. The output capacity is supplied by the caller.
The old argument named `compressedSize` actually limits decoded output bytes;
the fourth argument skips decoded bytes. Neither describes physical input size.

Host sanitizers and H700 checks exercise actual SDK command construction,
bidirectional copies, full-width callbacks, all completion destinations and
Yaz0 overlapping references across a skipped prefix. They do not exercise the
entire JKRAram/JKRDecomp worker lifetime or establish decoded wave readiness,
active DSP synthesis, audible output or game boot. Yay0's original decoder and
the remaining resource/native-view integrations still require separate work.
