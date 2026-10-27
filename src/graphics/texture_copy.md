# Native EFB texture copies

GXCopyTex flushes the native command stream and writes only to an explicitly
registered writable image span. Allocation-scoped leases preserve canonical
texture reads while keeping loaded assets read-only. Interior destinations
remain bounded by the same lease; expired, unaligned and short spans fail
before backend dispatch. Backend failure latches the GX context.

The initial domain is RGB8/RGBA6 EFB color, non-AA, progressive, unity scale,
identity filter, and complete tiles in RGB565, RGB5A3, RGBA8 or A8. Other formats,
depth copies, filtering and half-scale copies fail explicitly. The copy uses
its configured rectangle and tile-row stride, independently of raster scissor.
Copy-clear honors separate RGB, alpha and depth masks and the configured24-bit Z.

The GLES backend reads only the source rectangle, then encodes canonical tiled
bytes: 4x4 RGB565/RGB5A3 tiles (32 bytes), 4x4 RGBA8 tiles (64 bytes, AR/GB
planes), or8x4 A8 tiles (32 bytes). A8 stores only the expanded EFB alpha.
RGB8 copies use opaque alpha. RGB5A3 selects opaque RGB5 when the truncated
three-bit alpha is7; otherwise it writes A3RGB4. Tile-row padding is untouched.
This is a synchronous correctness path, not a performance claim: frequent
copies will need GPU-resident texture handling. Temporary CPU storage is bounded
by one640x456 RGBA8 rectangle (1,167,360 bytes).

An EFB format change preserves the physical24 color bits while reinterpreting
three8-bit or four6-bit components. RGBA6 values use MSB expansion in the RGBA8
backing texture. A GPU pass applies that conversion before partial clears,
draws or copies; complete color replacement can omit it. It preserves depth.
The transfer surface is shared with display copy/VI and remains640x456.

The contracts come from pinned Petari GXFrameBuf.c/GXTexture.c, the GX manual's
texture-copy and texture-format sections, and independent format arithmetic.
The RGB5A3 alpha branch was cross-checked against Dolphin's software encoder;
no implementation was imported. Host tests exhaust all24-bit format values,
check fixed texture bytes, and exercise actual SDK bounds and writable leases.
Mali validation checks pixels, cropping, tile padding, masked clears and format
transitions. These checks do not establish original-Wii numerical precision or
complete game rendering support.
