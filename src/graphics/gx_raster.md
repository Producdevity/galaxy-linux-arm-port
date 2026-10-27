# GX raster capture

`capture_raster` owns the draw's viewport, clipped scissor, SU coordinate scales,
pixel/depth/blend controls, field state and fog registers. The quad offset is
subtracted from both viewport and scissor. GX inclusive scissor endpoints become
a half-open lower-left rectangle. The viewport is not clipped or rounded.

`plan_gles_raster` is the initial GPU integration domain, not complete GX support.
It admits integral viewports with default quad offset, scissor contained inside
the viewport, smooth unculled RGB8 triangles and ordinary blending. Depth,
interlace, fog, logic operations, reduced EFB formats and other unsupported
settings fail explicitly. The draw layer also validates topology and sampling.
The GPU sink must enforce `GL_MAX_VIEWPORT_DIMS` to prevent silent driver clamping.

Original viewport depth units remain unmodified; GLES D24 equivalence is not
established. The RGB8 backing has opaque alpha with alpha writes disabled. The SDK alpha-update
flag is preserved in the snapshot but has no effect in RGB8, which has no alpha
plane; it must not prevent an otherwise valid draw. Dithering also has no effect
in RGB8 ([GX manual, section 11.4](https://www.davidgf.net/downloads/gcwii/gx.pdf));
the GLES dither state remains disabled.
Framebuffer copies, clears, tokens and other BP side effects are outside capture
and must be handled or rejected by the command sink when written.
