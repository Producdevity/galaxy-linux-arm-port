# Native collision resources

ResourceHolder converts `.kcl` members once, retaining their original archive
bytes. A game-heap disposer owns a native header and host-allocated geometry.
Heap disposal releases the payload; queries do not allocate or reparse it.

The 56-byte disk header is distinct from the native pointer-bearing header.
Positions, normals and prism fields retain their original numeric values.
The unused prism preceding the first triangle can overlap the normals section.
Native headers carry an explicit triangle count, including generated meshes.

Octree links are u32 values; prism lists are u16 values and can overlap links
in the original file. Native storage uses separate word and halfword views,
retargeting leaves to preserve those overlaps and shared lists. Input is bounded
at 32 MiB; output is at most twice the input size, rounded to word alignment.
The 1,016 ObjectData meshes use 51,013,946 original bytes and 61,851,580 native
bytes in total. This is corpus size, not a claim about resident gameplay memory.

Generated collisions keep native pointers and encode their single root link as
a native u32. Special single-root traversal avoids negative shifts. Unprepared
headers are rejected instead of being fixed up in place.

All 1,016 original meshes pass actual SDK bounds calculations and repeated heap
clearing on host sanitizers and SP. Synthetic queries cover triangle vertices,
point hits/misses, subdivided and empty leaves, generated meshes and failed-load
rollback. This does not establish complete gameplay physics or moving-render
fidelity. Implementation inputs are pinned Petari KCollision, CollisionParts,
DynamicCollisionObj and ResourceHolder, plus original private collision files.
