# Native display copy and VI

GXCopyDisp flushes prior native GX commands, validates a registered full-width
XFB destination, and submits a real display copy. The three startup framebuffer
allocations are explicitly registered by GameSystemObjHolder. Their storage must
outlive the GX context; arbitrary, interior, overlapping and oversized outputs
are rejected. A view becomes presentable only after a completed copy. Driver
failure latches the GX context and prevents stale presentation.

The admitted domain is the original 640x456 EFB, RGB8/RGBA6, non-AA, progressive
copy, gamma1.0 and unity Y scale. Even source X/width, copy rectangle, 32-byte row
stride and actual target capacity are checked. Other scale/gamma/field/format
cases fail explicitly. This is not a claim of complete GX copy support.

The seven configured weights collapse to previous/current/next-row weights in
the non-AA domain. The GPU applies them, then converts to limited-range YUV and
filters chroma horizontally at1:2:1 before packing canonical Y0,U,Y1,V bytes.
Original Petari JUTDirectPrint decimal coefficients define the initial integer
conversion. An independently written CPU reference checks the GPU arithmetic;
this does not establish original-Wii rounding precision. Primary format sources
are pinned GXFrameBuf.c, JUTDirectPrint.cpp and Nintendo's GX manual section12.5
and Advanced Rendering section14:
- https://pokeacer.xyz/wii/pdf/GX.pdf
- https://pokeacer.xyz/wii/pdf/Advanced_GX.pdf

A shared fixed640x456 RGBA8 GPU transfer texture uses1,167,360 bytes.
It also stages EFB format reinterpretation; display copies use its left half. Readback writes the
actual registered XFB with its row stride; padding remains untouched. Conversion
has no per-frame CPU pixel loop or temporary frame allocation. Copy-clear follows
readback and honors independent RGB, alpha and depth-update masks. It converts
clear color to EFB format and preserves the requested24-bit depth, independently
of raster scissor. Existing MainLoop clear behavior retains its default depth.

SDL VI output reads the selected completed XFB at native retrace boundaries,
including CPU direct-print edits, uploads its visible rows and displays a4:3
viewport in the actual drawable. It does not present the current EFB after each
draw. Chroma reconstruction and RGB conversion use explicit integer arithmetic;
black VI output never dereferences a framebuffer. Graphics allocations inside
VI use host storage. The frontend owns SDL environment and physical mode.

The initial VI domain accepts full-frame native LCD output; AA and field-rendered
sources fail. It does not emulate analog encoder/trap-filter circuitry. SDL
window/context and the bound GX owner remain live throughout retraces; stop VI
before releasing their dependencies. Normal game exit/worker teardown remains a
separate integration requirement.

The SDK tests verify byte order, target bounds, masks, primary direct print and
failure propagation. Renderer boundary tests check inherited transfer state and
failure latching. Muted SP hardware validation compares RGB8/RGBA6 filtering,
clear, padded subrectangles and selected older-XFB presentation against the
reference. Those tests do not establish full-game fidelity or gameplay speed.
