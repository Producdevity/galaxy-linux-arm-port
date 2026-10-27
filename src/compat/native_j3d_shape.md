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
