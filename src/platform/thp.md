# Native THP movies

The decoders and metadata parsers come from `starlet::thp` (Starlet's `src/thp/thp.md`).
`thp_video_decoder.cpp` and `thp_resources.cpp` keep their state off the game's heaps, return
Petari's THP types and report failures as asset errors. Starlet's audio decoder reproduces Petari's
THPAudioDecode exactly; `thp_audio_equivalence_tests.cpp` compares them on random records.

The player retains Petari's streaming ring and four-stage YUV TEV draw. Three
stable source leases cover the movie's mutable planes and retire before their
buffer is released. Frame table and read sizes are decoded field by field.
Player state shared with DVD and audio callbacks uses the native OS gate.

Host sanitizer tests cover malformed bounds, audio ordering/rounding, allocation
ownership, current-plane captures and repeated source lifetime. Synthetic frames
check every Huffman path, zero runs, restarts, partial MCU rows and malformed
input against a reference IDCT. Optional original movie inputs exercise video/audio packets.
