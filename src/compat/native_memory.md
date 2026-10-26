# Native game memory utilities

Patch 0038 adapts pinned Petari Game/Util/MemoryUtil.cpp. Byte copies use memmove
so unaligned addresses and in-place message-tag replacement have defined native
behavior. Zero/fill use byte memset; no Wii cache-line instruction or pointer
truncation is retained. Empty spans perform no access. NewDeleteAllocator pairs
its byte-array allocation with delete[]. Other heap selection policy is unchanged.

The save checksum adds explicit big-endian 16-bit serialized words and their
complements modulo 65536, preserving the original ignored trailing odd byte.
This only establishes checksum semantics: SaveDataFileHeader and the remaining
save payloads still need explicit native/wire conversion before save I/O is valid.
No existing save is modified by these tests.

Host sanitizer and H700 tests cover all source/destination offsets modulo16,
lengths0..256, both overlap directions, fill canaries, fixed checksum vectors and
actual MEMAllocator allocation/free on a native game heap. The message suite
links this implementation in place of its earlier copyMemory fixture.
