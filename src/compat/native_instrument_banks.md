# Native instrument banks

The native JASBNKParser reads IBNK v1 through the bounded audio-resource service.
All 48 banks in the original RMGE01 startup archive use this version. Other
versions fail explicitly. The decoder validates chunks, counts, offsets, finite
scalars, effect types and oscillator indices before creating game objects. A
65,536-record budget and 32 MiB source limit bound temporary metadata.

As in pinned Petari, the header size limits chunk starts. Some original final
LIST payloads extend that value by four bytes; their entire contents must still
fit the live bounded parent. The resulting bank extent bounds all instrument
pointers. Short zero terminal padding is accepted, nonzero padding rejected.

The factory creates original JASBasicBank, JASBasicInst, JASDrumSet and effect
objects, copying envelope points into native-endian game-heap storage. Oscillator
indices retain shared identity. Bank numbers are decoded before registration;
the primary bank constructor clears its full native pointer array. No host
metadata pointers survive construction. Temporary metadata uses host storage;
the requested JKR heap owns the completed bank graph and must outlive it. The
primary section-heap lifetime and bulk reclamation remain in effect. Partial
allocation failure propagates instead of silently omitting an instrument.

The test checks malformed resources, native fields, empty slots, signed envelope
points and primary note/percussion parameter selection. `--corpus SMR.szs`
constructs every original startup bank and compares its populated fields. These
checks do not prove sample loading, active DSP mixing or audible game playback.
