# Native THP movies

Movie bytes remain canonical big-endian. Bounded parsers produce native metadata
and validate frame component extents before either decoder sees a packet. Audio
uses Petari's THPAudioDecode with a native temporary header, original predictor
rounding, and R,L sample order. Signed negative shifts are replaced by equivalent
64-bit multiplication. Silent stereo output sizes use sample widths, not pointers.

Video uses the installed FFmpeg THP codec through its official typed API. Header
and runtime major versions must agree. Packet, dimension, stride and destination
bounds are checked; decoded YUV420 samples are tiled directly into GX I8 planes.
No scaling or color conversion occurs in the decoder. Codec state and its shared
library owner allocate outside transient game heaps.

The player retains Petari's streaming ring and four-stage YUV TEV draw. Three
stable source leases cover the movie's mutable planes and retire before their
buffer is released. Frame table and read sizes are decoded explicitly; no Wii
struct or pointer is treated as a native serialized image. Player state shared
with DVD and audio callbacks uses the native OS gate.

Host sanitizer tests cover malformed bounds, audio ordering/rounding, allocation
ownership, current-plane captures and repeated source lifetime. Optional original
movie inputs exercise actual video/audio packets. Corpus decoding and quad
capture are component proof; they do not prove full playback or gameplay.
