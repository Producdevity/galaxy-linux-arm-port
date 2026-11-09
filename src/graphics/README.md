# GX SDK bridge

Galaxy draws through Starlet's GX command core and OpenGL ES renderer
(`third_party/starlet`; its `src/gx/decoder.md` describes the command contract).
The game keeps its own SDK GX code. Petari patches route the SDK's command writes
through the typed writer in this directory, which feeds Starlet's `Decoder` in
command order; [native_gx_sdk.md](native_gx_sdk.md) describes that bridge, its
source registry and its threading. [native_copies.md](native_copies.md) covers the
game's display and texture copies, and the other `native_*.md` notes cover state,
textures, startup and display lists.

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
