# Native J3D shape commands

J3D base-only array updates use registered GX tokens, rather than Wii physical
address masks. They preserve the stride installed by the model's command list.
NBT aliases the normal array. Null bindings publish an unregistered high sentinel, preventing index offsets
from reaching another allocation;
unused attributes need no storage, while an indexed read from that base fails.

Shape texture-matrix expansion keeps original command/index bytes and adds only
the requested matrix attribute. Resulting command storage owns its GX lease and
participates in scene-heap disposal. Private game data is never tracked.

Host sanitizer and SP CPU tests cover base rebinding, actual indexed draws,
stride preservation, NBT routing, inactive/active null arrays, command expansion
and disposal. This does not establish complete J3D/GLES rendering support.

Primitive-only matrix groups can retain a separate triangle command stream. It
preserves triangle order, winding and every attribute byte, including degenerate
triangles. Runs stop at 65,535 vertices; storage is bounded to 32 MiB per group.
Nonzero VATs, lines, points and incomplete primitives retain their original
stream. Descriptor parsing uses the model's completed VCD/VAT commands.

CPU accessors keep the original stream for fur/index inspection. Only draw
submission selects the compact stream. Texture-matrix rewrites and extent edits
invalidate it; both buffers retain heap-disposal and GX source ownership.

The original garden terrain falls from 24,172 commands to 29, with all 1,355,592
triangle attribute bytes identical in an independent comparison. Mali tests
compare 14,008,320 color bytes and 108 depth samples across RGB8/RGBA6, blending
and depth cases. This establishes geometry/pixel preservation for those cases,
not a whole-game frame-rate result.
