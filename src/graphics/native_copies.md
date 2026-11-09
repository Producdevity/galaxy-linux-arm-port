# Native copies, MainLoop clear and VI

Starlet plans and performs copies and clears (`src/gx/display_copy.md`,
`src/gx/texture_copy.md` and `src/gx/efb_clear.md` in Starlet). This note covers
Galaxy's side: which destinations the SDK calls accept, which game clear Starlet
replaces, and how the copied frames reach the screen.

## Display copies

GXCopyDisp flushes prior native GX commands, validates a registered full-width XFB
destination, and submits a display copy. The three startup framebuffer allocations
are registered by GameSystemObjHolder. Their storage must outlive the GX context;
arbitrary, interior, overlapping and oversized outputs are rejected. A view
becomes presentable only after a completed copy. Driver failure latches the GX
context and prevents stale presentation.

SDL VI output reads the selected completed XFB at native retrace boundaries,
including CPU direct-print edits, uploads its visible rows and displays a 4:3
viewport in the drawable. It does not present the current EFB after each draw.
Chroma reconstruction and RGB conversion use integer arithmetic; black VI output
reads no framebuffer. Graphics allocations inside VI use host storage. The
frontend owns SDL environment and physical mode.

The initial VI domain accepts full-frame native LCD output; AA and field-rendered
sources fail. It does not emulate analog encoder/trap-filter circuitry. SDL
window/context and the bound GX owner remain live throughout retraces; stop VI
before releasing their dependencies. Normal game exit/worker teardown remains a
separate integration requirement.

A display copy's clear does not change the MainLoop clear, which keeps its default
depth.

The SDK tests verify byte order, target bounds, masks, primary direct print and
failure propagation.

## MainLoop clear

The primary MainLoop uses a constant-color quad with an ALWAYS depth comparison
and a 4x4 Z24X8 texture containing 0xffffff. The native-only call replaces that
quad with a clear; the original GX state setup and restoration remain in order. It
flushes pending SDK state before capture and rejects display-list recording or
missing backends. This does not replace arbitrary GX draws.

## Texture copies

GXCopyTex flushes the native command stream and writes only to a registered
writable image span. Allocation-scoped leases preserve canonical texture reads
while keeping loaded assets read-only. Interior destinations remain bounded by the
same lease; expired, unaligned and short spans fail before backend dispatch.
Backend failure latches the GX context.

The game's render modes set the vertical filter to {32,0,32,0,0,0,0}, and the
Comet Observatory copies with it enabled. Rows below the frame take no filter in
Starlet, which matches the game: the blur writes its strips with the filter off,
and the screen-wobble loops (patch 0199) only copy one strip past the frame
without reading it.

The SDK tests exercise texture-copy bounds and writable leases.
