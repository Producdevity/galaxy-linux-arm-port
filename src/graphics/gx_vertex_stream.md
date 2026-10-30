# Stream vertex loading

`append_stream_vertices` converts one GX draw into an interleaved record holding
only the present attributes (`StreamFormat`), in the transform shader's input
units, plus triangle-list indices. Values are bit-identical to `capture_vertices`
for every position, normal/NBT, color, texture-coordinate and matrix-index
format, canonical or native-endian array, view or copy source; a randomized host
test compares 4,000 layouts. Disabled vertices keep zeroed slots, fully
disabled primitives are dropped, and partially disabled primitives, lines and
points are rejected. Failures restore both output vectors. `append_stream_records`
converts the vertices of a line or point draw the same way, without indices, and
rejects index-disabled vertices; the caller expands them (`gx_line_point`).

Layouts without explicit matrix indices carry no per-vertex matrix words; the
renderer supplies `stream_matrix_latches` as a constant attribute. Optional
`StreamArraySpans` report the consumed byte range of each indexed array so a
caller can validate reuse of converted geometry.
