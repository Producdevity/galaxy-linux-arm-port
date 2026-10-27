# GLES draw integration

The renderer admits the existing RGB8/no-depth path and RGBA6 copy-mode draws.
RGBA6 captures an owned pixel snapshot at the same revision as the geometry,
transform and TEV state. Its shader uses the existing candidate_v1 pixel helper,
then expands six-bit codes into the RGBA8 attachment. RGB and alpha masks remain
independent GL write masks. Dither uses EFB coordinates; forced alpha is applied
after TEV alpha testing. Blending, logic, depth and unsupported texture domains
remain explicit rejections in the RGBA6 path.

Changing the attachment's logical format requires a complete replacement. The
planner can prove one restricted case: an untextured, constant-color four-vertex
quad covering the entire EFB, with full viewport/scissor and both channel masks,
no depth effects, and a passing constant alpha test. Partial, masked or scissored
draws cannot reinterpret the old format. A full explicit clear is the other
supported format boundary.

Native JUtility::TColor converts logical 0xRRGGBBAA words by component instead of
reading a native-endian integer from RGBA bytes. This preserves both FIFO colors
and J2D's alpha-dependent choice of copy/blend mode. The original J2D context and
orthographic projection implementation remain primary Petari code; its TColor
assignment comes from the existing JKRThread source owner.

The models in [gx_pixel.md](gx_pixel.md) and the transform/TEV modules retain their
stated numerical limits. CPU/GPU agreement verifies their implementation; it is
not an original-Wii precision or full-game visual acceptance result.
