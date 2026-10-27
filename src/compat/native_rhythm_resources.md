# Native rhythm resource storage

The primary chord, music-effect and remix callers receive decoded native
metadata without modifying canonical archive bytes. Pointer-only inputs require
an exact live resource or expandable-heap allocation. Unknown pointers fail.

Remix decoding follows Petari's `AudRemixMgr::setRemixSeqResource`: the leading
index words are skipped, group identities are ordinal, and each group owns its
timing words, track identities and four signed fields per note. Counts and
serialized extents are checked before allocation. Native arrays preserve their
addresses when published; reload replaces them only after successful decoding.
The source may be released afterward. Active sequencer users must be quiescent
before reload or destruction.

Host ASan/UBSan and RG35XX SP checks compare every field in all six original
remix groups, including actual melody lookup. Fixtures cover negative words,
malformed counts, unknown pointers, reload and source lifetime under the real
scoped allocator. The original chord/ME corpus also passes on expandable and
solid heaps. Real SP game startup now passes remix initialization and reaches
speaker-resource loading. These checks do not establish sequence playback,
audio synthesis or a rendered game title.
