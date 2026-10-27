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
The supported processing domain has no active voices. Enabled mode-1 effect
lines are admitted only with registered live histories whose complete configured
span is zero. Since every accepted signal and filter history is zero, linear
routing, delay and filtering retain their exact zero fixed point. This does not
render nonzero input or effect tails. Each completed subframe publishes F355FF00 and invokes
the actual JAS request callback. The callback must consume the mailbox entry.

Active voices, nonzero effect histories, work-token commands and four-channel frames remain
unsupported and fail explicitly. There is no successful silent fallback for
these operations, and no wave-load-ready flags are fabricated. This domain
proves startup/lifetime/address/control integration; it does not prove music,
effects, audible playback or game boot. AI device/DMA pacing is provided by the
separate [native AI transport](native_ai.md). Original WSYS and IBNK v1 resources
have native bounded readers. General voice synthesis, sample decode and
pitch/filter/effect processing remain required.

Calls belong to one audio worker, except atomic mixer-level configuration,
borrowed effect-history registration and quiescent owner-controlled shutdown.
The primary effect setter and subframe processing share the actual JAS critical
section. Registration bounds each borrowed history before the primary clear;
processing validates the current descriptor against that span before reading.
The fixed 20 KiB per-line bound covers the pinned game's allocated buffers;
other configurations remain unsupported. Table/frame
storage remains borrowed and live through processing. Audio-only SDK cache
calls become host coherence fences; these do not implement graphics cache or
GPU completion semantics. Shutdown clears borrowed pointers before arena
release. Tests use actual JASDsp startup and memory on both host and H700.

Patch0081 gives JASAudioThread::create an explicit message-queue handoff after
real DSP tables, channel pools and DMA startup. Native threads cannot rely on
console priority scheduling to initialize those objects before their creator
continues. This is a completed initialization signal, not a wave-ready flag.

The queue is initialized in `create()` before resume, not in the inline library
constructor: the game supplies a strong alternate constructor in
`Game/System/Overwrite.cpp`. The actual SP executable passes this handoff, native resource initialization
and zero-history effect processing. Its next failure is the unadapted sound-name
table reader. All 85 host sanitizer tests pass. Zero-history DSP checks also
pass on SP, including rejection of active voices, nonzero history, forged
pointers and oversized spans before any output or completion. Complete audio
initialization and game boot remain unverified.
