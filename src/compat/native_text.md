# Native text contract

`PetariChar16` is `char16_t` in C++ and `uint16_t` in C. Both interfaces require
2-byte size and alignment. Host `wchar_t`, host wide libc symbols, and host
standard-library headers retain their normal ABI. No `-fshort-wchar` is used.
Lengths and capacities count code units, not Unicode scalar values or bytes.
Memory routines include embedded zero units; string routines stop at zero.
The nw4r reader continues returning each 16-bit glyph code separately, including
the individual units of surrogate pairs.

## Provenance

The only implementation source is Petari
`470e9cea44760a6c70851207a13c5caa68c4db37`:

- `src/MSL_C/wstring.c`: length, copy, padded bounded copy, unsigned comparison,
  and character search. Native loops avoid forming a pointer before an array.
- `src/MSL_C/wmem.c`: counted memory copy and search.
- `src/MSL_C/wprintf.c`: `parse_format`, `long2str`, `longlong2str`,
  `__wpformatter` integer/string branches, and the bounded output contract.
  Native implementation separates argument retrieval from unsigned magnitude
  conversion, so signed minima and LP64 types do not depend on PPC widths.
- `src/MSL_C/mbstring.c:14-41` and `src/MSL_C/locale.c:37-47`: C-locale narrow
  characters map one unsigned byte to one 16-bit unit. `%s` is not UTF-8 decoding.

These are explicit adaptations, not a link of MSL libc. The formatter does not
import PPC `va_list`, MSL `FILE`, global locale state, or the floating-point
representation inspected by the original formatter. It uses native varargs and
copies its input `va_list`; callers retain ownership of their list.

## Formatting scope

Supported conversions are `d i u o x X c s` and `%%`. `%ls` and `%lc` accept
16-bit text and a promoted 16-bit character. Integer lengths are `hh h l ll j z t`
and use the corresponding native argument types. Width, precision, `*`, and
`- + space # 0` flags are supported for integer conversions; string/character
width and string precision are supported. MSL zero-filled string fields are
retained. `#` counted strings are unsupported. Width/precision above the MSL
509-unit field limit are rejected. There is no pointer, floating-point, `%n`,
locale-dependent, or generic host-wide conversion.

`petari_text_[v]format` returns a nonnegative count excluding the terminator on
success. It returns `PETARI_TEXT_TRUNCATED` (-1),
`PETARI_TEXT_UNSUPPORTED_FORMAT` (-2), or `PETARI_TEXT_INVALID_ARGUMENT` (-3).
With valid destination/capacity it terminates even on truncation or unsupported
conversion. Capacity zero writes nothing. This is not a snprintf sizing API.
Null string arguments produce empty strings, as in MSL.

Game call sites use `petari_text_[v]format_checked`: any error writes a narrow
diagnostic and aborts. This prevents an error result becoming a pointer offset
or unsigned tag length. It does not silently copy an unsupported format.

The pinned `setTextBoxFormatRecursive` callers use `%d`, `%03d`, and `%d/%d`;
the `addNumberFontTag` format caller uses `%d`. Other literal callers use
`%02d` through `%06d`, `%ls`, `%ls `, `%ls%s%ls`, `?`, and empty strings.
Data-derived formats remain in `PowerStarList.cpp:542,627,642`: localized galaxy
and race names and `makeRaceBestTimeString` output. Their actual asset contents
are not yet validated. They are not the early system-message initialization
path. Unsupported formats in those paths deliberately stop execution until the
asset contract is established.

## Migration boundary

Patch 0025 migrates the connected Game/nw4r declarations, template instances,
literals, RFL name members and textual NWC24 interfaces. `FileSelectFunc`
now copies at most ten name units and terminates the eleventh. The original
`ReplaceTagProcessor` argument-list copies use `va_copy`/`va_end`.
`convertUTF16ToASCII` preserves the original 0x01..0xff byte projection without
assuming big-endian host memory. JUT narrow encoded-byte strings are unchanged.

This does not make the message runtime ready:

- BMG and layout text still need explicit big-endian ingestion into native units.
- Message tags still overlay host bytes and structures; logical packed-byte
  access, odd-offset ruby extraction, and normalized tag writers are pending.
- `CustomTagProcessor` still writes native string pointers into original
  four-byte tag slots. It needs native bindings before runtime use.
- RFL size/offset assertions check text widths only. Native bitfield layout and
  database/wire endianness are not established; no raw serialization is enabled.
- NWC24 text payload encoding remains an explicit wire-boundary requirement.

Tests execute the adapted routines, original patched `FileSelectFunc` and
`FileSelectIconID`, and original patched nw4r `CharStrmReader`. RFL data and
localized-message providers in that test are fixture boundaries. Native
C/C++ assertions agree on text members. Host ASan/UBSan and both H700 test executables pass. The tests
do not prove text rendering, message-resource ingestion or boot.
