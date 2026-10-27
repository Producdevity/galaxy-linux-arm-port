# Native HOME menu

The PowerPC RSO loader is replaced by a small native Resume/Restart/Exit menu.
It consumes real KPAD trigger edges, ignores the opening HOME edge once,
requires confirmation before restart/exit and returns the selections expected
by HomeButtonLayout. Sound events use its supplied callback; volume is not
modified. Menu state belongs to the game/render thread and is cleared by the
application owner after game consumers stop.

Opaque triangles and an embedded geometric font use the normal GX SDK bridge.
The menu sets its UI raster state explicitly. Tests validate control/lifetime
behavior, bounded geometry and actual draw capture/GLES planning on host/H700.
This is CPU draw-path proof, not a screenshot or complete game-render proof.
It does not execute or claim to reproduce Nintendo's Wii system menu module.
