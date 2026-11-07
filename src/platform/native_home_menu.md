# Native HOME menu

The PowerPC RSO loader is replaced by a small native Resume/Restart/Exit menu.
It consumes original KPAD trigger edges, ignores the opening HOME edge once,
requires confirmation before restart/exit and returns the selections expected
by HomeButtonLayout. Sound events use its supplied callback; volume is not
modified. Menu state belongs to the game/render thread and is cleared by the
application owner after game consumers stop.

Opaque triangles and an embedded geometric font use the normal GX SDK bridge.
The menu sets its UI raster state. Tests validate control/lifetime
behavior, bounded geometry and draw capture/GLES planning on host/H700.
The tests cover the CPU draw path. It replaces Nintendo's HOME menu module with
a small native menu.
