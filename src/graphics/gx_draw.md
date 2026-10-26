# Owned draw packets

`capture_draw` joins vertex, transform, TEV, raster and texture captures at the
synchronous GX draw boundary. It reads each consumed texture map once and owns
its texels. Same-address source mutation cannot change an earlier packet. TEV
stage, coordinate and map indices remain independent. Unused encoded inputs do
not require resources, including alpha operands replaced by color comparison.

The retained-byte limit covers packet payload. Component limits separately bound
scratch; callers must bound aggregate packets. Capture and provider exceptions
propagate. There is no source-address cache or assumption that a registered
address is an immutable content generation.

`plan_gles_draw` initially admits orthographic triangles in the raster module's
explicit domain, with unmodified coordinates and matching min/mag filtering at
LOD0. It rejects unsupported effects and mixed snapshot revisions. It currently
validates transformed vertex arithmetic on the CPU; this is a correctness check,
not the intended final performance path. Consumed projective Q must stay positive
and away from zero. SU size scales are divided by each stage's map dimensions;
there is no texture flip or added half-texel offset.

Shader keys encode structural transform/TEV choices and the draw schema.
Dimensions, coordinate scales, color registers and alpha references are uniforms.
Filtering and color quantization use documented candidate arithmetic; original
GX interpolation/rounding and full 3D fidelity remain unverified.
