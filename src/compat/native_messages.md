# Native message contract

Implementation source: Petari `470e9cea44760a6c70851207a13c5caa68c4db37`,
`Game/System/MessageHolder`, `Game/Screen/{MessageTagSkipTagProcessor,ReplaceTagProcessor,CustomTagProcessor}`,
`Game/Util/{StringUtil,MessageUtil}`, `Game/NPC/TalkNodeCtrl`, and nw4r `lyt_textBox`.
The bounded byte/BCSV readers are this project's independent asset readers.

`BmgFile` accepts the inspected RMGE01 UTF-16 shape: INF1 records of 12 bytes,
DAT1, and optional FLW1/FLI1 in that order. Counts, sizes, indices, terminators,
and tag spans are checked against the physical resource extent. The original
main-language files declare a header size ending at DAT1 despite including flow
sections. Their last FLI1 section omits its 16 alignment-padding bytes. These
specific shapes are admitted; partial records, partial padding, unsupported
encoding/order/record sizes and other overruns fail with `AssetError`.

DAT1 is decoded into owned `PetariChar16` words without changing offsets:
original byte offset / 2 locates the same message. INF attributes are decoded
explicitly. FLW type 1 is a message, type 2 a branch (two u16 tail fields), and
type 3 an event (one u32 argument). This distinction follows the actual
`TalkNodeCtrl`/`TalkMessageCtrl` consumers. Unused branch bytes and FLI record
contents are not assigned new semantics. MessageId lookup uses decoded BCSV
strings and indices. `MessageData` owns the result independently of archive
resource lifetime; its archive constructor uses `getResSize`, the extent of the
returned member bytes, not the decompressed-size query.

Message tags use native 16-bit words with logical big-endian byte fields.
Length and group are the high and low bytes of the header word. Getters and
writers combine numeric words explicitly. Odd-byte ruby text is copied through
logical byte reads; it is never exposed as an unaligned character pointer.
Number-font output is limited to the tag's one-byte length field. Known payload
shapes and ruby/color bounds are checked during ingestion and TextBox mutation.

String arguments are borrowed pointers in a per-processor table keyed by tag
word offset. The original four-occurrence limit remains. Numeric arguments use
two explicit words. `countMessageChar` receives the same table for alpha timing.
Successful TextBox replacement/append and buffer release clear bindings;
render `reset` does not. Invalid committed text clears the buffer and bindings
and throws. Callers continue to own the bound strings and must keep them alive
while the current textbox message uses them.

The test target compiles the actual patched MessageData, LayoutCoreUtil,
replacement/getter/writer, TextBox, CustomTagProcessor, counting and nw4r stream
code. Its graphics/resource fixtures fail if rendering is invoked. It checks
endian metadata/flow values, argument varargs, Unicode, odd ruby, native pointer
bindings, reset/replacement/append/free lifetimes, and nearby malformed inputs.
Optional arguments are pairs of original `message.bmg` and `messageid.tbl` paths;
no original asset bytes are stored in the repository tests.

The AArch64 composed test exposed the original non-inline `TVec2<f32>` header
constructor specialization. Patch 0027 adds `inline` without changing its body.

This is message ingestion and text-lifecycle proof, not rendered boot proof.
BRLYT/font resource decoding and glyph/GX output remain separate work. Existing
replacement APIs retain their destination-capacity preconditions; the tested
system/error/logo messages fit their original buffers. No RFL bitfield or wire
serialization behavior is changed.
