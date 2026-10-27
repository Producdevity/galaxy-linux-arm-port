# Native GX startup and copy state

The actual pinned GXInit.c default-state sequence and GXFrameBuf.c copy-state
formulas execute through the native command decoder. Physical register mappings,
write-gather setup and console shutdown registration are replaced by the native
startup hook. The returned FIFO descriptor retains full-width caller-owned
buffer pointers and validated capacity/watermarks; hardware fetching, breakpoint
scheduling and GPU completion are separate work.

Each NativeGx retains two bounded canonical source leases for the SDK's immutable
default texture and dummy array. Repeated initialization reuses exact spans.
Native PE poke configuration is stored separately from draw-state BP registers.
Performance-counter setup currently admits NONE/NONE; requests for hardware
measurements fail explicitly. Clearing disabled counters does not report invented
GPU timings. GXCopyDisp is implemented by the native display-copy bridge; GXCopyTex
effects remain unresolved for the renderer.

Host sanitizers and H700 tests execute original SDK initialization for all four
regional branches using a VI-format fixture, validate default textures/arrays,
PE state and copy/filter/scale formulas, and check resource limits. This establishes
state emission and formulas, not framebuffer-copy effects or full game rendering.

MainLoop's immutable 4x4 clear-depth texture is converted from the original word
constants to a 32-byte-aligned, canonical big-endian byte array. Its complete
64-byte span is retained by the GX context before GXInitTexObj; repeat setup
reuses the same lease. This fixes a real-entry missing-source failure and avoids
feeding little-endian word bytes to the texture decoder. This does not implement
Z24 texture sampling or the clear draw itself; unsupported draw state still fails.
