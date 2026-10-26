# Native DSP startup/control domain

This is an independently authored CPU implementation of the startup/control
calls used by pinned Petari's JASDsp and JASDriver. It uses the primary Petari
callers and protocol constants, with ordinary full-width host buffer addresses.
It does not execute the embedded Nintendo DSP microcode or depend on another
Galaxy port's implementation.

DspBoot establishes the audio-worker owner and its request callback. Setup
registers the native 64-channel/effect/coefficient tables and the actual ARAM
backing. A stereo frame contains up to ten 80-sample subframes. Voice groups
must be released in order 0,1,2,3; only the final group completes a subframe.
The supported processing domain has no active voices or enabled effects, whose
correct output is zero. Each completed subframe publishes F355FF00 and invokes
the actual JAS request callback. The callback must consume the mailbox entry.

Active voices, effects, work-token commands and four-channel frames remain
unsupported and fail explicitly. There is no successful silent fallback for
these operations, and no wave-load-ready flags are fabricated. This domain
proves startup/lifetime/address/control integration; it does not prove music,
effects, audible playback or game boot. AI device/DMA pacing still needs a
native implementation. General voice synthesis, sample decode, pitch/filter/
effect processing and audio-resource native views remain required.

Calls belong to one audio worker, except atomic mixer-level configuration and
owner-controlled shutdown after workers/callbacks are quiescent. Table/frame
storage remains borrowed and live through processing. Audio-only SDK cache
calls become host coherence fences; these do not implement graphics cache or
GPU completion semantics. Shutdown clears borrowed pointers before arena
release. Tests use actual JASDsp startup and memory on both host and H700.
