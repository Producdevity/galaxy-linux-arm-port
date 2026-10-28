# Direct GLES submission

`GlesRenderer::draw_direct` reads each draw completely during the decoder
callback and records it into a segment; GL submission happens at the next EFB
access, presentation, idle boundary or 16 MiB of pending payload. A segment
uploads its vertices, 32-bit indices and transform uniform blocks with one
`glBufferData` each and replays the records with state diffing. Adjacent records
with identical program, state, uniform block, textures, samplers, vertex run and
matrix latches merge into one ranged draw.

Programs are cached by `direct_program_words` (gx_direct.md). Per-draw state is
replanned when BP or XF-register revisions change; the 3,328-byte transform
block is rebuilt when XF memory or registers change. Draws whose vertex records
are byte-identical are skipped: every triangle has zero area on GX and GL. The
SDK's XF flush primitive is such a draw.

Textures are cached by address, image word, level count, TLUT content and CMPR
model and uploaded as immutable RGBA8 levels; sampling state uses sampler
objects. Each entry's source bytes are content-hashed once per frame, or on
every use with `verify_textures`, and after `invalidate` reports overlapping CPU
writes. Converted indexed geometry is reused only while the FIFO bytes match
exactly and every consumed array span hashes unchanged, checked on every use.

EFB texture copies stay GPU-resident: a shader writes the texels the copy's
sample format decodes (`decode_texture_copy`). A later lookup at the same
address with that format, size, one level and natural tile stride samples the
copy directly; any other overlapping lookup first materializes it with a
readback and `store_texture_copy`, reproducing the CPU encoder's bytes.
Unregistered writable ranges release their copies. Display copies render YUYV
into a per-XFB texture that VI presentation samples, so XFB memory is not
written. Because no CPU-visible GX result remains pending, `wait_until_idle`
only submits records; presentation still waits for the previous frame.

These are owner-thread GL objects and budgets (textures, programs, geometry),
excluding driver allocations; they are not whole-device RAM acceptance.
