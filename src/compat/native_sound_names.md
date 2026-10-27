# Native sound names and identities

The native BSTN reader follows pinned Petari's root/section/group offset layout.
It decodes big-endian counts and offsets into owned sections, groups and strings;
shared offsets are decoded once. Sparse sections/groups and null item offsets
retain their query behavior. Counts are bounded by the sound identity fields,
offset-table work by the input extent, and decoded strings by the 32 MiB resource
limit. Publication is transactional. Input bytes remain immutable and may be
released after initialization; borrowed returned names require the owner to live
and users to be quiescent before reset, reload or destruction.

Patch0089 propagates the actual BSTN extent from JAU's solid-heap copy. Unsized
calls require a bounded audio dispatch scope or exact registered resource;
parent-heap capacity is never used to infer a resource length.

Patch0090 defines sound identity operations on the canonical numeric word:
section in bits31..24, group in23..16, item in15..0. Complete assignment writes
all bits without reading a default-constructed value. Partial setters preserve
other fields of an initialized identity. The primary SE-manager fallback uses
the getter rather than inspecting the console union layout.

The primary AudSoundNameConverter still creates the records and hashes. Its
native index sorts record numbers by hash and serialized order, then resolves
hash collisions by the full name. It does not infer group positions from a name
prefix. The original table maps SE_SM_SIGNBOARD_HEY to0x000a00eb; the old prefix
shortcut missed it. Duplicate names choose their first serialized identity.

Host ASan/UBSan and RG35XX SP compare all3487 original names and lookups across
three sections/seventeen groups on expandable and solid heaps. Tests cover
sparse/shared offsets, truncated/invalid inputs, source lifetime, canonical
identities, real hash collisions and deterministic duplicate handling. On SP,
native metadata plus the actual converter uses478352 bytes in a solid heap.
These are name/identity checks, without audio synthesis or game-boot proof.
