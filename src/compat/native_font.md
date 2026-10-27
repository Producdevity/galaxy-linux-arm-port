# Native font resources

Implementation source: Petari `470e9cea44760a6c70851207a13c5caa68c4db37`:

- `libs/nw4r/include/nw4r/ut/{fontResourceFormat,ResFont,ResFontBase,Font}.h`
- `src/nw4r/ut/{ut_ResFont,ut_ResFontBase,ut_Font,ut_CharStrmReader}.cpp`
- `src/RVL_SDK/gx/GXTexture.c` (`__GXGetTexTileShift`, `GXGetTexBufferSize`)
- `src/Game/System/GameSystemFontHolder.cpp` and `src/nw4r/lyt/lyt_textBox.cpp`

The original mapping, fallback, metrics, and glyph-cell calculations remain in
ResFontBase. Sparse lookup now indexes decoded 16-bit words with a half-open
binary search; it neither aliases words as structs nor forms a pointer before
an empty scan array. No predecessor port implementation is used.

## Serialized and native contracts

`BrfntView` accepts a bounded immutable span. It reads big-endian values without
native overlays. Header and section extents, exact body-offset links, unique
FINF/TGLP blocks, acyclic complete width/map chains, map ranges/order/indices,
width rectangles, and tiled sheet byte counts are checked before attachment.
Section search is logarithmic and cycle detection is linear in section count.
An allocation span may include trailing bytes beyond the declared file; all
font references must stay inside the declared file and their section.

The admitted first-boot format is RFNT 1.4, big-endian, texture font type 1,
FINF/TGLP/CWDH/CMAP sections, mapping methods 0/1/2, and GX I4/IA4/RGB5A3 sheets.
All four pinned FontEncoding values select their existing reader. The six
original RMGE01 fonts inspected are UTF16. RFNT 1.2, relocated RFNU, GLGR,
unknown sections/map methods, and other sheet formats fail explicitly; they
are not silently approximated. The parser requires the inspected section
shapes with at most their ordinary four-byte alignment padding.

`NativeFontData` owns decoded FINF/TGLP scalars and typed width/map arrays.
Ordinary pointer links refer only to these stable native allocations. Map
words move into the native state; glyph sheets are never copied or modified.
The upstream mutable sheet-pointer type remains for GX ABI compatibility;
consumers must treat its original bytes as immutable.

`SetResource(buffer, size)` returns false for malformed/unsupported input and
leaves an unattached font unchanged. Attaching over an existing resource also
returns false. Allocation failures propagate. The legacy `SetResource(buffer)`
obtains bounds only for an exact live JKR archive resource or known allocation
base, through the native archive resolver. It never guesses bounds from an
unknown pointer's header. U8 interior resources use the explicit-size overload:
TextBox obtains that size from `ResourceAccessor::GetResource` and cleans up
its allocated font/string buffer before propagating attachment failure.

## Ownership and removal

The source and sheet bytes remain borrowed. Their archive/cache allocation
must outlive every font and C++ copy referring to them. `RemoveResource` and
font destruction release metadata, never the resource bytes. GameSystemFontHolder
removes the embedded font before its archive and decompressed backing bytes.
It publishes replacement fonts only after all five attachments succeed;
failed attachments release temporary fonts without substituting another font.

The metadata/disposer anchor is scoped to the source's owning JKR heap when
available, otherwise the current JKR heap. Width/map storage uses host memory;
scene-heap disposal releases it. The final game/test executable must link
`petari_scoped_new`, as with other native heap-backed metadata. Heap destruction
requires quiescent font/source users. The disposer retires any GPU lease before
the anchor storage is reclaimed.

Ordinary ResFont C++ copies share metadata, so setters on one copy are visible
through the others and remain valid after the original is detached. Independent
attachments to the same original bytes own independent metadata. This differs
from the original in-place FINF aliasing: the pinned callers do not modify line
feed/default widths, and alternate-character setters use distinct font files.
There is no global font metadata cache or source-size registry.

CharWriter retains the complete validated sheet span when first drawing a
resource font. Copies retain the metadata/lease; independent attachments share
an exact GX registration. Last-owner removal retires the source. Native tokens
also participate in CharWriter's texture-cache identity, so reattaching the same
address reloads the texture instead of using a retired token. CPU-only lookups
and attachment require no bound graphics context.

## Verification boundary

`petari_native_fonts_test` calls actual adapted nw4r lookup/reader/metrics code:
all map methods, empty scans, missing/fallback characters, signed metrics,
unaligned input, source immutability, copied setters, independent attachments,
removal/reattachment, source-heap selection across temporary-heap destruction,
truncations, invalid links/cycles/indices/sheet spans, and unsupported formats.

Passing original `.brfnt` paths additionally checks every 16-bit character code
against a separate linear disk oracle and verifies original sheet pointers and
rectangles. `--archive Font.arc` exercises actual JKR resource resolution and
GameSystemFontHolder's complete-font publication and malformed-second-font
cleanup. The file-receive boundary in that test supplies the mounted archive;
embedded archive discovery/decompression is explicitly outside that fixture.
The message suite now links real fonts and tests TextBox's resource-size and
failure-cleanup path. Its graphics boundaries still fail explicitly.

Automatic CharWriter captures pass host ASan/UBSan and SP tests for the five
original Font.arc files, gradients and picture/message tags without fixture
registrations. Tests cover independent/copy ownership, a one-source token budget,
same-address reattachment without resetting the writer, and repeated scene
clears. These are headless SDK/packet checks; they do not prove the font fix's
physical screen rendering or gameplay.
Original font assets are private validation inputs and are not shipped here.
