# Assets and graphics

Facts about file formats and GX that the code in `src/assets/`, `src/game/` and `src/graphics/` relies on. Starlet decodes and renders GX (`third_party/starlet/src/gx`).

## Asset formats

Readers take the original big-endian bytes and throw `AssetError` on malformed input. Views stay valid only while their backing `Bytes` is alive.

- Yaz0: the caller gives an output limit. The decoder accepts overlapping back-references, unused control bits and trailing padding, and stops the final run at the size in the header. Yay0 is not supported.
- RARC: the 20-byte file record has a runtime cache slot that the host never reads. Lookup folds ASCII case like `CArcName`. Bytes of 128 and above are hashed and compared as signed chars. The root `..` entry has no parent.
- BCSV: field names use the signed-char JGadget hash. String offsets are relative to the end of the row data. Signed reads follow JMapInfo: full mask, no shift, LONG/SHORT/BYTE only; LONG_2 is unsigned.
- KCL: the 56-byte file header differs from the native header, which holds pointers. Octree links are u32, prism lists are u16, and the two overlap in the file. The native copy keeps a word view and a halfword view and retargets the leaf links. Prism 0 is unused and can overlap the normals.
- AST: some streams end with a final block up to 32 bytes per channel short; the missing tail reads as zero.
- File loads (`FileRipper`): raw files are padded to 32 bytes with a zeroed tail, and the input limit is the file length, not the aligned transfer size.

## GX bridge

Petari's SDK GX code stays. Patches route its command writes through a typed writer that feeds Starlet's decoder in command order. Memory is named by token, never by native pointer.

- Every array, texture image, palette and display list is registered as a `NativeSource` before the SDK call that names it. The registration borrows the memory and must be released before the memory goes away. Its key is a 32-byte-aligned token, and ranges must not overlap.
- Texture and palette base tokens must fit BP's 24-bit field after a shift by 5, so tokens at or above `0x20000000` fail. Texture objects are 40 bytes on LP64, and copies keep the full `userData` pointer.
- A palette load transfers the whole region (256 entries, 512 bytes, by default), even for a 16-entry object. The source must cover that range.
- Display lists are recorded as the console's bytes. Ending a recording pads to 32 bytes and restores the SDK state cache when context saving is on. A list nested in another list must be registered, and playback fails once that registration is released.
- Light, texture, palette and region initializers only fill the caller's object, so loading threads may call them.
- Position, normal and texture matrices accept any float bits, like XF memory. Particles can produce NaN, and the console clips the result.
- Draw-sync callbacks wait for an EFB snapshot and run at a later completion wait or display copy. Pending callbacks run before a scene is destroyed, because the next scene reuses the same token range.
- The game's render modes set the vertical copy filter to {32,0,32,0,0,0,0}. Rows below the frame are not filtered; the game never reads them back.
- The game loads texture objects whose memory it has just freed. The console reads whatever is there. Player builds call `forgive_bad_sources`, which reports the first such call and skips them, where other builds stop.
