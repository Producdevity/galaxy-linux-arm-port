# Native DSP processing

This independent CPU implementation serves pinned Petari's JASDsp/JASDriver
calls using full-width host buffers and ARAM offsets. It uses Petari's callers,
control protocol and AFC coefficients; it does not execute DSP microcode or
include another Galaxy port's implementation.

DspBoot establishes the audio-worker owner and request callback. Setup registers
64-channel, effect and coefficient tables. A stereo frame contains up to ten
80-sample subframes. Groups must be released in order 0,1,2,3. The final group
validates processing before advancing voices or writing output, then publishes
F355FF00 and invokes the actual JAS callback, which must consume the mailbox.

TChannel initialization clears its borrowed native source. Wave setup validates
canonical PCM8, PCM16 or AFC data in the registered ARAM backing and constructs a
fixed-cache [playback cursor](jas_wave_decoder.md). Fractional Q12 pitch uses
Petari's four-tap, 64-phase resampling coefficients with persistent history and
bounded zero input while draining a finite tail. Exact unit-rate voices need no
rate conversion. Oscillator programs (0xF0 plus the type, patch 0178) generate
at the output rate with the Q12 pitch as phase step: type 0 is a square wave and
type 3 one with a quarter duty cycle, both at +-0x4000, and type 1 a full-scale
saw. Their 16-bit phase persists between subframes; they finish only when
stopped. Other oscillator types fail. Signed Q15 bus products accumulate in wide stereo sums; the
master gain preserves unity for `setDSPMixerLevel(1)`, and final samples saturate
to s16. Direct gain changes ramp over eighty samples. Automatic stereo panning
uses the primary quarter-sine table and a separate volume ramp; direct-mode
fields are ignored in that mode. Its reverb amount (`_52`, Q15) sends the panned
front-left and front-right signal to the inputs of effect lines 2 and 3 (0x0E80,
0x0EE0); rear positions fail. Direct-mode sends may also target the inputs of
the four effect lines (0x0DC0, 0x0E20, 0x0E80, 0x0EE0); rear and other buses fail.

Pause retains source position. A forced stop ramps current direct/automatic gains
to zero over one80-sample subframe and sets the finish flag; paused voices finish
without consuming source. Primary JAS acknowledges completion and resets the
voice before reuse. This envelope is a native policy, not verified DSP-microcode
rounding or timing. Finite completion sets the actual JAS finish
flag; acknowledgement remains in primary code. Unread/cache counts and the next
encoded ARAM offset are published to the CPU-visible fields. Tests cover impulse
response, phase/progress, pan endpoints, ramps and saturation. Bit-exact DSP
microcode equivalence has not been established.

Each resampled voice sample passes through up to three stages, in the
microcode's order, all floored and saturated to s16 with history kept per voice
across subframes. A nonzero IIR slot 4 (JASTrack's distortion parameter) applies
y[n] = y[n-1] + ((x[n] - x[n-1]) * c >> 7) with c unsigned: a gain of c/128 on
every step whose saturation clips loud input. The low five mode bits give an FIR
length over the eight FIR coefficients, c[0] on the oldest of the newest N inputs
as in the effect-line filter; reversing the taps would only change the phase
response. JASTrack::setFIR only ever selects eight taps, so longer lengths are
rejected. Mode bit 5 runs a biquad on the first four IIR coefficients:
y[n] = (c0 x[n-1] + c1 x[n-2] + c2 y[n-1] + c3 y[n-2]) >> 15. The identity set
{0x7fff, 0, 0, 0} passes samples through unchanged. The sequence cutoff table
and the voices seen in Gateway Galaxy are low-pass filters of this form with
unity-range DC gain. Patch0159 bounds JASTrack::setIIR to the four coefficients
supplied by both primary callers and clears the remaining slots; it previously
read past those inputs. Tests check each stage and the full chain against
reference arithmetic, history across subframes, saturation, source consumption
and rejection before output or voice progress.

Effect lines are delays of `_2` subframes over their registered histories. Each
subframe a line reads the block it wrote that long ago, preceded by the previous
block's last eight samples, and runs the 8-tap Q15 filter over that window:
mode bit 0 filters before the line's two weighted outputs, bit 1 after. The
result seeds the line's input bus, voice sends add to it, and the bus is written
back as the newest block. The window makes an unfiltered return trail its block
by eight samples. Outputs to the main buses are supported; outputs to effect
inputs or rear buses, other modes, surround, FIR lengths over eight, invalid stop
flags, work-token commands and four-channel output remain explicit failures. These limits are incomplete
integration, not optional gameplay settings or successful silent fallbacks.
No wave-ready flags are fabricated. Tests prove supported output and rejection
boundaries; they do not prove game boot, streaming playback or audible device
output. [AI transport](native_ai.md) provides separate DMA/output pacing.

Calls belong to one audio worker, except atomic master gain, effect-history
registration and quiescent shutdown. Effects and processing share the actual JAS
critical section. Registration bounds histories before primary code clears them.
Voice storage is fixed global state so resets do not place all 64 contexts on an
audio-thread stack. Borrowed pointers are cleared before arena release. Cache
operations provide host coherence, not graphics completion.

Patch0081 adds an explicit initialization handoff after tables, channel pools and
DMA startup. The queue is initialized in `create()` because the game supplies an
alternate constructor in Game/System/Overwrite.cpp. This is initialization
completion, not a fabricated wave-load signal. Patch0141 connects primary voice
initialization and wave setup without changing the channel's console layout.

Patch0142 makes the two-byte mixer descriptor independent of native byte order,
skips unused direct routing in automatic mode, initializes temporary gains and
bounds the six bus rows and twelve routing entries before access.

Patch0143 carries the allocated per-channel stream byte extent in native wave
metadata. PCM stream callbacks may shorten the current window, grow within that
extent, change future loop bounds or stop looping. The current end can precede
the next loop start. Source position, FIR history and fractional phase survive
those edits. Pointer/cache tampering and limits outside the allocation fail
before any voice advances; all voices validate before output. Producer/refill
ordering remains in primary JAS queues. A ring refill does not allocate or copy
the whole stream.
