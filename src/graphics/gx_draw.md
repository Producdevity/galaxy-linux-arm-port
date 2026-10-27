# GLES draw integration

The current domain is orthographic triangles, RGB8 fixed-function blending,
and RGBA6 copy/blend/subtract arithmetic. Capture validates owned vertex,
transform, TEV, texture, raster and pixel snapshots at the same state revision.
Unsupported projection, depth, fog, sampling and logic cases fail
explicitly; this is not complete game rendering support.

GX front faces are clockwise on screen. The SDK swaps its public cull-mode
bits into BP hardware encoding; the renderer maps that encoding to GLES face
rejection with clockwise front faces. Culling disables the full-replacement
shortcut, since a rejected primitive cannot replace existing EFB storage.

RGBA6 blending uses coherent ARM or EXT framebuffer fetch, discovered from the
current context. A missing extension rejects destination-dependent draws before
GL mutation. The shader fetches after TEV alpha comparison, converts expanded
RGBA8 storage back to six-bit codes, and applies the existing integer pixel
arithmetic. GL blending stays disabled. The shader identity includes the fetch
dialect. Destination-dependent draws cannot qualify as full EFB replacements.

Coherent fetch preserves API primitive order, including overlapping triangles
inside one draw. The contracts are the Khronos extension specifications:
- https://registry.khronos.org/OpenGL/extensions/ARM/ARM_shader_framebuffer_fetch.txt
- https://registry.khronos.org/OpenGL/extensions/EXT/EXT_shader_framebuffer_fetch.txt

Mali-G31 validation checks all64 factor pairs, subtract, write masks, forced
alpha and dithering, including overlapping quads in one draw. This checks GPU
agreement with the explicit candidate pixel arithmetic; original-Wii numerical
precision remains unverified. EXT shader generation has host coverage; the SP
runtime exercises ARM fetch.
