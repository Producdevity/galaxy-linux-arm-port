# Native AI transport

The SDK bridge owns immutable snapshots of valid, 32-byte-aligned DMA buffers,
with native-width address/getter contracts. A programmed buffer becomes active
at the next transfer boundary. Consuming its exact stereo-frame count triggers
one completion, then the registered callback; changing the pending buffer does
not reset the in-flight position. Stop and callback replacement serialize with
native interrupt scopes. Backend close drains callbacks before heap teardown.

The primary JAS path interleaves its second/right DSP plane before its first/left
plane (`JASAiCtrl.cpp`/`JASCalc::imixcopy`). The bridge supplies native S16 L/R to
SDL. It uses SDL's consumed-sample clock rather than a separate software timer.
JASDriver's nominal rate times1.0008897 rounds to32028 or48043 integer Hz for
SDL, within0.002% of the primary reported rate. This is a native transport model,
not cycle-accurate AI-FIFO hardware emulation.

Callbacks allocate no sample buffers. SDK reprogramming copies at most the
original DMA register limit (0x7fff*32 bytes); active and pending snapshots bound
retained sample storage to twice that limit. Invalid spans, device failures and
callback exceptions are observable errors. Device reconfiguration and binding
teardown require a quiescent owner outside callback/native critical scopes.

The SDL backend uses firmware libraries and the default route, preserving system
volume/mute settings. Digital counters permit muted device validation. Native DSP
voice/effect synthesis and original WSYS/IBNK metadata decoding are separate;
transport initialization neither marks waves ready nor discards active voices.
