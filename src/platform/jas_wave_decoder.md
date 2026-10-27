# JAS sample decoding

The decoder consumes canonical sample bytes without allocations or source
mutation. JAS format 0 decodes a nine-byte AFC frame into sixteen signed samples;
formats 2 and 3 decode signed PCM8 and big-endian PCM16. AFC predictor coefficients
come from Petari's canonical `DSPADPCM_FILTER` table. History contains the two
most recent saturated samples and is returned explicitly for the next frame or
restoration at an encoded frame. Negative fixed-point predictions round downward.
Input and coefficient extents are checked before decoding.

`JasWaveCursor` keeps a sixteen-sample cache, source position and loop count;
reading and rewinding allocate no memory. A finite wave stops at its declared
sample count. A looped wave stops its first pass at the loop end, restores the
saved history for the frame containing the loop start, decodes that frame and
skips its prefix. The nominal sample count may exceed the stored data when only
the shorter looping prefix is played. Validation bounds that reachable prefix.
Reading a finished cursor returns false without modifying the output sample.
All storage stays live. AFC data and coefficients remain immutable; a PCM-ring
producer may refill retired slots with synchronization between writes and reads.
`set_pcm_window` changes a current PCM read limit separately from the next loop
range, without consuming data or resetting phase in its caller. The next loop
start may lie beyond the current limit. Growth is bounded by the original byte
span; invalid updates leave playback state unchanged.

The block result reports consumed bytes and valid samples; its unused storage is
not audio. Callers must respect playback bounds independently of encoded
alignment padding. Format 1 (AFC2) and oscillator formats are not implemented and
throw; they do not return silence. Pitch resampling, per-voice filtering, bus
mixing, effects and the JAS DSP channel handshake remain separate integration
work. This decoder alone does not enable active DSP voices.
