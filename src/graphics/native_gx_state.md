# Native GX state and CharWriter

Patch 0041 links the actual pinned Petari `GXGeometry.c`, `GXTransform.c`,
`GXLight.c`, `GXBump.c`, `GXTev.c` and `GXPixel.c` alongside the existing attribute
and texture modules. Commands enter the same bounded decoder as immediate
vertices and display lists. This supplies SDK state emission; it does not expand
the independent renderer's admitted drawing domain.

The actual `__GXSetDirtyState` dispatch order is retained: SU texture dimensions,
BP mask update, generation mode, VCD/VAT, channel colors and controls, texgen,
matrix indices, viewport, then projection. Bits `0x1fffff1f` are implemented;
other dirty bits latch failure before dispatch. The existing native begin/flush
and display-list lifecycle still owns recording bounds, context restoration,
nested source lifetimes and first-error behavior. Every new cache-mutating entry
checks binding and callback reentry before accessing its cache or object.

`__GXUpdateBPMask` is intentionally the original no-op. Pinned
`src/RVL_SDK/gx/GXBump.c` contains only `return;`, `configure.py` marks the file
`MatchingFor(ALL)`, and all four regional symbol maps give this function size
`0x4`. Dirty bit 2 therefore dispatches this actual source function. It is not a
new implementation that reports success for missing functionality.

## Native representation

The PowerPC matrix/projection/light FIFO writers are replaced with scalar typed
writes in the same word order. Native destinations are null placeholders and
are never dereferenced. Matrix IDs must fit their XF memory bank; indexed
texture matrices still read only explicitly registered, bounded sources.
Projection inputs and viewport parameters must be finite. Position, normal and
texture matrices take any float bits, as XF memory does (patch 0173): particles
can produce NaN, which the console loads and its vertices clip. The caller
provides valid fixed-size typed objects to these synchronous immediate APIs;
those object pointers are never interpreted as command-stream addresses.

Every native consumer sees the same public/private `GXLightObj` type, with named
fields, size 64, alignment 4 and color at offset 12. Copies and C value arguments
retain all fields without aliasing an opaque integer array as a different type.
The light writer emits the original three zero reserved words, packed color,
then twelve float words. Texture ABI and resource contracts remain those of
[patch 0040](native_gx_texture.md).

SDK colors and signed S10 components are packed explicitly in RGBA order. Float
bit extraction uses `memcpy`. TEV preset tables are read through their named
fields; their `unsigned long` bitfield storage is not reinterpreted as a native
32-bit BP word. Native `nw4r::ut::Color` integer assignment/conversion also uses
explicit RGBA packing. The unused native `ToU32ref` alias accessor is removed;
there are no pinned callers outside its own original implementation.

First binding seeds cached BP register IDs and the original `0x1000000` Z scale
from `GXInit.c`, in addition to the previously implemented texture regions. It
does not execute hardware `GXInit`, initialize every raster/transform register,
or implement copy/preload/FIFO synchronization. Indirect, fog and other actual
SDK state can be emitted; consumers must reject unsupported rendering behavior.
Finite/range checks prevent invalid array indexing, indirect float-to-integer
conversion and undefined fog shifts. This is not a claim that the full renderer
supports those effects.

## Actual original-font fixture

`cmake/NativeCharWriter.cmake` builds the unchanged `ut_CharWriter.cpp`. Include
it after `NativeFonts.cmake`. With testing enabled it also provides
`galaxy_native_charwriter_fixture` and `galaxy_native_charwriter_tests`.

The reusable `tests/graphics/native_charwriter_fixture.hpp` accepts an existing
`NativeGx` and explicit font bytes through `charwriter_fixture::Font`. The caller
keeps those bytes, a native font heap and the active binding alive. The fixture
retains one canonical registration for all original tiled sheets, reusing it
for every draw. Destruction releases the registration without freeing the font
bytes. It neither owns a renderer nor retains callback views.

Call `charwriter_fixture::inherited_state()` to seed explicit 640x456 orthographic
projection, viewport, scissor, matrices, clipping, depth, alpha test, pixel format
and write masks. Then `font.draw(gradation, mapping)` calls the actual SetupGX
and Print paths with fixed nonwhite RGBA colors, alpha, scale and position.
Gradation 0/1/2 selects none/horizontal/vertical; mapping selects the actual one-
or two-stage font TEV path. A supplied CommandSink receives the actual commands
and can synchronously capture an owned DrawPacket, then render it.

The fixture's sampler comes from CharWriter itself: clamp, matching linear
minification/magnification, LOD/bias zero, anisotropy one, edge LOD disabled.
The SU dirty flush reaches State before its U16 frac15 glyph coordinates are
captured. I4/I8 use raster RGB with texture-modulated alpha; IA/RGBA use modulation.
Color mapping and gradients exercise packed color behavior without white-only
false positives.

The test accepts zero or more original `.brfnt` paths. It always runs an
independent synthetic I4 resource and, for each supplied original font, verifies
six actual glyph draws, metrics, colors, texture source addresses, sampler/TEV
state, unchanged source bytes and owned capture admission. No game asset is
embedded in the test or shipped with this patch. GPU/device pixel verification
is a separate step.
