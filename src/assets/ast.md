# AST stream metadata

The reader decodes original big-endian STRM/BLCK metadata into native values.
Samples remain unchanged. It validates channels, codec, file/sample extents,
configured block size and ARAM ring capacity. Read offsets/counts are checked
before DVD I/O; exact read lengths and block payload spans are required.

Eleven original streams have short final blocks, up to 64 bytes below their
declared channel spans. Only a bounded final tail is accepted; the caller
initializes that missing tail to zero. Normal blocks cannot use this allowance.

Patch 0140 applies these checks to JASAramStream. Reading the two-channel title
header directly on little-endian ARM gave 512 channels and an oversized read into
the small shared buffer, corrupting neighboring heap metadata.

Host sanitizers validate all 74 original streams. This covers metadata, block
boundaries and EOF handling, not PCM/AFC synthesis, DSP effects or audible audio.
