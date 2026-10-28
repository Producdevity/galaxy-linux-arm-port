# Native sequence collection

Read BSC header, group tables and sequence entry offsets as big-endian bytes.
Metadata tables may be unaligned and exact table aliases are retained. Sequence
entry points may precede tables or share bytecode; reject pointers into metadata
or outside the declared file. Declared size excludes trailing archive padding.

Initialization validates unique tables once and publishes fields transactionally.
Only temporary host metadata is allocated. The collection borrows immutable
canonical bytes through its original lifetime; no bytecode copy or endian overlay
is created. Queries retain the collection base and decoded entry offset because
BMS jumps are base-relative. Copied BAA collections pass their explicit extent;
borrowed collections require a live audio-resource span.

This validates collection metadata, not the BMS virtual machine or DSP effects.
