# Compatibility layer

`src/compat` adapts the patched Petari sources to a 64-bit little-endian host. These rules apply to all its files.

## Resources

- Original files stay big-endian and unmodified. Readers check the bounds and decode into native structures. Bytes are never cast to structs.
- Pointer-only entry points (`ARCInitHandle`, `JKRMemArchive::mountFixed(data)`, `JMapInfo::attach(data)`, `JASBNKParser` and similar) accept only a mounted resource or the base of a live `JKRExpHeap` allocation. The length is never taken from a header or from the enclosing heap. Callers that load from a solid heap or a static buffer pass the size.
- The archive or buffer must stay live and unchanged while any view, font, table or animation reads it.
- Native metadata that outlives a scene is in host memory (`HostAllocationScope`), because the game trims its heaps. A `JKRDisposer` on the owning game heap releases it.
- Inputs are capped at 32 MiB. The largest original archive is about 3.1 MB.
- JKR archives are RARC. nw4r layout archives are U8 (magic `0x55aa382d`) with at most 65,536 entries, 64 directory levels, 255-byte names and 4096-byte paths. RARC compressed members stay compressed through `getResource`; `readResource` decodes Yaz0. Yay0 is not implemented.

## Heaps

- Blocks hold native pointers: 24 bytes, 8-byte aligned. Sizes stay 32-bit and are limited to `INT32_MAX`.
- `sCurrentHeap` is thread-local; new threads select a heap before allocating. `sSystemHeap` and the heap tree are process-wide, and each heap has a recursive mutex.
- Global `new` and `delete` route to heaps only when the executable links `petari_scoped_new`. `delete` finds the owning arena by address, independent of the current scope.
- Solid heaps have no per-allocation headers and do not support size queries or resizing. Rewinding the tail destroys its disposers, so fonts, resources and draw snapshots must release their references first.
- Change or destroy the heap tree only while no thread uses it.

## Audio pools

- Each pool uses a recursive `OSMutex` where the console disabled interrupts.
- Chunk pools align every allocation to `max_align_t`. An inline task payload has to fit in a 1024-byte command chunk.
- Return all slots before destroying a pool. Its JKR heap must outlive it.

## Numerics

- Math runs in binary32, with `std::fma` where the paired-single code fused, and without fast-math.
- `reciprocal_sqrt` computes in double and rounds. It stays within the Gekko estimate's relative error of 1/4096, but doesn't reproduce estimate bits, FPSCR flags or NaN payloads.
- Table-driven sine and cosine keep the original index rounding and wrap.

## Text

`PetariChar16` is a 16-bit unit on every host, independent of `wchar_t`. Lengths count units. The formatter supports `d i u o x X c s %%` with `%ls` and `%lc`, and a width and precision up to 509. Game code calls the `_checked` variants, which abort on error, because the game would use the error value as an offset.

## Original file quirks

- BMG: main-language files declare a header size ending at DAT1 although they contain flow sections, and their last FLI1 section omits its alignment padding. FLW node type 1 is a message, 2 a branch, 3 an event.
- J3D animation: the last block can claim up to 31 bytes past the end of the file.
- IBNK: the last LIST payload can extend four bytes past the header-declared size.
- BAS: bytes 4..8 are the console's 32-bit control-pointer slot, zero in the file.
- Sound identity: section in bits 31..24, group in 23..16, item in 15..0. Name lookup resolves hash collisions by full name. The name's prefix doesn't always give the group: `SE_SM_SIGNBOARD_HEY` is an exception.
