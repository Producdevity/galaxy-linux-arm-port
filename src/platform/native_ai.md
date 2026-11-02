# Native AI transport

The SDK bridge owns immutable snapshots of valid, 32-byte-aligned DMA buffers,
with native-width address/getter contracts. A programmed buffer becomes active
at the next transfer boundary. Consuming its exact stereo-frame count latches the
pending buffer as the next transfer, then triggers one completion and the
registered callback, as the DMA does; a buffer programmed from the callback thus
plays after the latched one instead of replacing it. Changing the pending buffer
does not reset the in-flight position. If nothing was programmed since the last
latch, the device callback waits up to 12 ms for the audio thread, then replays
the previous buffer as the hardware would; waits, repeats and wait time are in
`native_ai_stats`. Stop and callback replacement serialize with native interrupt
scopes. Backend close drains callbacks before heap teardown.

The primary JAS path interleaves its second/right DSP plane before its first/left
plane (`JASAiCtrl.cpp`/`JASCalc::imixcopy`). The bridge supplies native S16 L/R to
SDL through its queue: a feeder thread pulls ~5 ms slices on a steady clock, so DMA
completions stay evenly spaced even when the device takes a large buffer at once, and the
queue level (device buffer plus four slices) keeps the device clock in charge of the rate.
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
