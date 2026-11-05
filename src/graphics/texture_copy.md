# Native EFB texture copies

GXCopyTex flushes the native command stream and writes only to an explicitly
registered writable image span. Allocation-scoped leases preserve canonical
texture reads while keeping loaded assets read-only. Interior destinations
remain bounded by the same lease; expired, unaligned and short spans fail
before backend dispatch. Backend failure latches the GX context.

The supported domain is RGB8/RGBA6 EFB color or high-byte D24 depth, non-AA and
progressive. Copies may use unity size or the requested 2x2 box reduction. Color
outputs include RGB565, RGB5A3, RGBA8, A8, R8/G8/B8 and video-range I8 luminance.
Other depth formats remain explicit failures. The copy uses its configured
rectangle and tile-row stride, independently of raster scissor.

The vertical filter's seven taps fold into weights for the rows above, at and below
each source row, as for display copies. Each RGB channel becomes the weighted sum
shifted right by six, kept to nine bits and saturated to 255; alpha is the row's
own. Outer rows clamp to the rectangle when its clamp bits are set and always to
the EFB. Depth copies filter the three D24 bytes the same way. Half-scale copies
filter each source row before the 2x2 average; whether the hardware rounds before or
after that average is not established. The game's render modes use {32,0,32,0,0,0,0},
and the Comet Observatory copies with it enabled. Filtered copies run the exact copy
shader or, without GPU residency, read the neighbouring rows back.
Rows below the frame take no filter: the blur writes its strips with it off, and the
screen-wobble loops (patch 0199) only copy one strip past the frame without reading it.
Copy-clear honors separate RGB, alpha and depth masks and the configured 24-bit Z.

The GLES backend reads only the source rectangle, then encodes canonical tiled
bytes: 4x4 RGB565/RGB5A3 tiles (32 bytes), 4x4 RGBA8 tiles (64 bytes, AR/GB
planes), or 8x4 single-channel tiles (32 bytes). A8 stores the expanded EFB alpha;
Z8 stores the high byte of D24, and I8 uses the display-copy luminance formula.
RGB8 copies use opaque alpha. RGB5A3 selects opaque RGB5 when the truncated
three-bit alpha is 7; otherwise it writes A3RGB4. Tile-row padding and unused
texels in partial edge tiles are untouched.
Half-size copies average each 2x2 source block with integer truncation before
packing. Source rectangles and clear masks retain their original EFB dimensions;
only destination storage uses the reduced dimensions. This does not lower the
game EFB resolution or change which effects run. Original-Wii rounding identity
for reduced copies has not been established.
This is the synchronous CPU path. With the direct renderer, copies instead stay
GPU-resident (gles_direct.md): `decode_texture_copy` defines the texels the
copy's sample format (I8, RGB565, RGB5A3 or RGBA8) decodes, and
`store_texture_copy` writes them back as exactly the encoder's bytes when a copy
must be materialized. Host tests cover 96 format, reduction and RGBA6 cases. Temporary CPU storage is bounded
by one 640x456 RGBA8 rectangle (1,167,360 bytes).

An EFB format change preserves the physical 24 color bits while reinterpreting
three 8-bit or four 6-bit components. RGBA6 values use MSB expansion in the RGBA8
backing texture. A GPU pass applies that conversion before partial clears,
draws or copies; complete color replacement can omit it. It preserves depth.
The transfer surface is shared with display copy/VI and remains 640x456.

The contracts come from pinned Petari GXFrameBuf.c/GXTexture.c, the GX manual's
texture-copy and texture-format sections, and independent format arithmetic.
The RGB5A3 alpha branch was cross-checked against Dolphin's software encoder;
no implementation was imported. Host tests exhaust all 24-bit format values,
check fixed texture bytes, and exercise actual SDK bounds and writable leases.
Existing Mali validation checks pixels, cropping, tile padding, masked clears and
format transitions. Dedicated Mali checks cover 72 RGB8/RGBA6 color, depth,
channel, reduced-size and partial-tile cases, including padding and preservation
of the source EFB.
These checks do not establish original-Wii numerical precision or complete
game rendering support.
