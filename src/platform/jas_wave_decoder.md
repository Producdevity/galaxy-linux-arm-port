# JAS sample decoding

The decoder consumes canonical sample bytes without allocations or source
mutation. JAS format 0 decodes a nine-byte AFC frame into sixteen signed samples;
formats 2 and 3 decode signed PCM8 and big-endian PCM16. AFC predictor coefficients
come from Petari's canonical `DSPADPCM_FILTER` table. History contains the two
most recent saturated samples and is returned explicitly for the next frame or
restoration at a loop point. Negative fixed-point predictions round downward.
Input and coefficient extents are checked before decoding.

The block result reports consumed bytes and valid samples; its unused storage is
not audio. Callers must respect wave sample counts independently of encoded
alignment padding. Format 1 (AFC2) and oscillator formats are not implemented and
throw; they do not return silence. Pitch resampling, per-voice filtering, bus
mixing, effects and the JAS DSP channel handshake remain separate integration
work. This decoder alone does not enable active DSP voices.
