# Native animation sound resources

BAS resources contain a big-endian count, a 32-bit null control slot and 32-byte
sound events. They cannot be cast to the native JAUSoundAnimation, whose control
pointer changes the following offsets on 64-bit hosts.

The bounded loader creates owned native events and uses Petari's existing
JAUSoundAnimationControl interface. Event ordering, IDs, float bits, flags and
byte parameters remain unchanged. Input bytes are immutable and may expire
after loading. The resource is anchored to the holder's game heap through
JKRDisposer; heap disposal releases its host-owned vector. Invalid extents,
serialized control pointers and unsafe event arithmetic fail before publication.
This establishes resource ingestion, not audible animation-sound fidelity.
