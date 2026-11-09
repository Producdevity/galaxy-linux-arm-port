# Native game arenas and ARAM

The startup owner supplies disjoint primary and secondary storage through
`configure_game_arenas`. Both allocations remain caller-owned until all heap,
DVD, rendering and audio users have stopped, the root heap has been destroyed,
and `release_game_arenas` succeeds. Configuration and teardown require quiescent
callers. No fixed console address or low-address host mapping is used.

`HeapMemoryWatcher::createRootHeap` (Petari patch 0049) calls
`create_game_root_heaps`, which creates the primary JKR root and an external
secondary child and returns the child for the game to keep as its graphics root;
the boot clears that pointer after `release_game_arenas`. The secondary prefix
reserves 0x4000 SDK bytes plus 0xe00000 usable audio bytes. The original JKRAram
constructor allocates that audio payload after ARInit's prefix; reserving only
the payload makes its remaining-size subtraction underflow. Graphics storage
begins after the full reservation. A pre-boot MEM2 high bound is honored.
Teardown clears borrowed pointers and the ARAM transfer registration.

ARAM addresses remain bounded 32-bit offsets. Main-RAM transfer addresses and the
alternate-ARAM backing pointer retain native pointer width. Transfers copy real
bytes synchronously under a service mutex, matching Wii aralt's immediate-copy
path. Invalid offsets, overflow, capacity exhaustion or missing initialization
fail with an error. Completion dispatch through JKRAramPiece remains separate.

The alternate-ARAM getter returns a pointer. The old DsetVARAM implementation
serializes a 32-bit console address, so its native definition is excluded
pending the software DSP implementation. This prevents host-pointer truncation.

Host sanitizers and H700 tests execute the game entry, fill the complete audio
payload beside live heap allocations, round-trip transfers through addresses
above 4 GiB, reject invalid ranges and verify teardown/reconfiguration. The test
uses 96 MiB backing storage and reached 98.72 MiB RSS on H700. Full-game physical
memory, driver allocations and repeated scene transitions remain unverified.

Native audio reserves 3 MiB from the existing 32 MiB primary arena. The console
1.875 MiB reservation exhausted its section heap with 1,120 bytes free during a
valid 20 KiB effect-buffer allocation on SP. The larger native reservation
passes that allocation and reaches the remix resource reader without growing the
32+64 MiB arenas. Scene/audio high-water use still needs measurement during
gameplay.
