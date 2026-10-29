# GX command core

`galaxy_gx_core` is a C++17 library with no GL, SDL or Petari build dependency.
Include `cmake/Graphics.cmake`; with `BUILD_TESTING`, CTest registers
`galaxy_gx_core`. The renderer implements `CommandSink` and the platform provides
`MemoryReader` over registered GX address tokens. No FIFO address is cast to a
native pointer. The memory reader returns canonical big-endian GX bytes. Native
mutable arrays/matrices need explicit typed views or conversion; copying host
little-endian memory into this interface is incorrect.

Use `Decoder::feed` for big-endian FIFO/display-list bytes, or the typed
`write_u8/u16/u32/f32` functions for Petari's write-gather replacements. All
paths mutate the same state in command order. `finish` checks a submission
boundary for a truncated command; it does not clear state. Errors latch, and
commands already completed remain applied. Discard a failed decoder. Exceptions
from callbacks or decoder allocation also latch failure before propagating with
their original type. The exception failure message is empty so handling an
allocation failure does not itself allocate. After catching one, subsequent
feeds cannot replay a partially processed command.

The decoder buffers at most one bounded command, reads every display-list call
into a fresh owned snapshot, and limits nesting, expanded input and command
count per feed. Nesting has an absolute ceiling of 64. These are configurable
work limits, not timing estimates.
Display-list contents must remain stable during `MemoryReader::copy`.

A draw with per-vertex matrix indices leaves its last enabled vertex's indices as
the current matrix indices, without changing the XF register image. Every write
of XF 0x1018/0x1019 restores the indices from the written word, including a write
of the value already held: J3D reloads an unchanged current matrix after skinned
shapes, and skipping it draws the next shape with a skinned joint's matrix.

Draw callbacks are synchronous. The state and raw vertex bytes are valid during
the callback; indexed vertex arrays and textures must be read/snapshotted there
before returning. Attribute `components` counts all components per vertex (nine
for NBT); `indices` distinguishes one NBT index from three separate indices.
The renderer still owns vertex expansion, reserved position-index skip markers,
primitive assembly, conversion/quantization and all rendering semantics.
A future asynchronous renderer must own all referenced data,
retain immutable palette blocks, and separately retire CPU and GPU resources.
No packet queue, GL resource lifetime or rendering implementation is supplied.
All BP writes reach the sink, which must explicitly reject operations it cannot
implement. CP state, XF writes, four indexed XF arrays, VCD/VAT vertex sizing,
TLUT loads and vertex-cache invalidation are decoded here. Unsupported opcodes,
CP addresses, formats and out-of-range transfers fail explicitly.

Palette offsets are relative to TMEM `0x80000`. A load creates immutable blocks
and advances generations even if the address and BP command repeat within the
same frame. A texture cache key must include its palette range generation and
format. Generations conservatively cover 512-byte blocks; no cache may treat an
unloaded palette range as valid. State copies preserve prior palette contents. Generations are local to one
Decoder lifetime. When replacing a decoder, a renderer retaining texture caches
must clear those caches or include its own decoder epoch in every palette cache
key; a new decoder may reuse the same numeric generations.

## Petari integration boundary

Pinned upstream: `470e9cea44760a6c70851207a13c5caa68c4db37`.
The required compatibility patch sites are:

- `libs/RVL_SDK/include/revolution/gx/GXVert.h`: `__GXCDEF1` through
  `__GXCDEF4` write `GXWGFifo` fields directly, including application inlines.
- `libs/RVL_SDK/include/revolution/gx/GXRegs.h`: `GX_WRITE_U8/U16/S16/U32/F32`
  write `gxfifo` fields for the SDK path.
- `src/RVL_SDK/gx/GXDisplayList.c`: `GXCallDisplayList` casts a native pointer
  to `u32`. Replace with registered address resolution; do not truncate it.
  `GXBegin/EndDisplayList` need a bounded recording destination in the bridge.
- `src/RVL_SDK/gx/GXAttr.c`: `GXSetArray` converts pointers through
  `GX_PHY_ADDR`; array registrations need the same address-space contract.
- `src/RVL_SDK/gx/GXTexture.c`: image and palette base addresses also use
  `GX_PHY_ADDR`; register original big-endian asset views, not native structs.
- `src/RVL_SDK/gx/GXTransform.c` and `GXLight.c`: PPC assembly writes matrices
  and lights to the hardware FIFO; their native replacements must use the same
  typed writer and preserve command order.

## Sources

Independent implementation against pristine Petari's `private/cp_reg.h`,
`private/xf_mem.h`, `private/tx_reg.h`, and SDK GX command emitters (`GXAttr.c`,
`GXTexture.c`, `GXDisplayList.c`, `GXTransform.c`, `GXVert.h`, `GXRegs.h`).
The [Nintendo GX manual v1.00](https://www.davidgf.net/downloads/gcwii/gx.pdf)
sections 4.3–4.6, 7 and Appendix C describe vertex/display-list state semantics.
Tests call this implementation with independently specified register values,
byte streams and expected snapshots. No predecessor port implementation or
shader/test source is used.
