# Native sound metadata

The BST reader decodes bounded big-endian section/group tables into owned native
SE, BGM and stream records. Per-slot type flags remain separate from shared
payloads. Common headers are real objects; consumers no longer reinterpret an
unrelated record as a common header. Stream paths borrow immutable canonical
bytes retained by the same owner. No host-endian asset image is produced.

Patch0138 propagates the exact JAU solid-copy extent, removes native raw-table
access and routes common-header/path consumers through explicit queries.
Unsized calls require a live audio dispatch or registered resource span. Counts,
offsets, work and decoded payload are bounded. Reload publication is transactional;
returned pointers require a live owner and quiescent users before reset/reload.

Host sanitizers and SP validate all3487 original entries, including75 streams,
on expandable and solid heaps. Fixtures cover sparse/shared data, every record
field, malformed/truncated input, source lifetime and heap release. These are
metadata checks; they do not establish streamed audio or a successful game boot.
