# Native THP movies

Movie bytes remain canonical big-endian. Bounded parsers produce native metadata
and validate frame component extents before either decoder sees a packet. Audio
uses Petari's THPAudioDecode with a native temporary header, original predictor
rounding, and R,L sample order. Signed negative shifts are replaced by equivalent
64-bit multiplication. Silent stereo output sizes use sample widths, not pointers.

Video frames are baseline JPEG with 4:2:0 sampling, decoded natively. As in the
SDK's THPVideoDecode, the entropy-coded data has no 0xFF00 byte stuffing and no
restart markers: a restart interval only realigns the bit stream to a byte and
resets the DC predictions. Huffman decoding follows T.81 F.2.2.3 with a 9-bit
lookup; the inverse DCT is the AAN float algorithm, which matches FFmpeg's THP
decoder to within one sample step. Blocks are written straight into 8x4 GX I8
tiles in decoder scratch, and a frame reaches the game's planes only after it
decodes completely. Packet, dimension and destination bounds are checked, and
decoder state allocates outside transient game heaps.

The player retains Petari's streaming ring and four-stage YUV TEV draw. Three
stable source leases cover the movie's mutable planes and retire before their
buffer is released. Frame table and read sizes are decoded explicitly; no Wii
struct or pointer is treated as a native serialized image. Player state shared
with DVD and audio callbacks uses the native OS gate.

Host sanitizer tests cover malformed bounds, audio ordering/rounding, allocation
ownership, current-plane captures and repeated source lifetime. Synthetic frames
check every Huffman path, zero runs, restarts, partial MCU rows and malformed
input against a reference IDCT. Optional original movie inputs exercise actual
video/audio packets. Corpus decoding and quad capture are component proof; they
do not prove full playback or gameplay.
