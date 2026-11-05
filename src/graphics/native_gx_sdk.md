# Native GX SDK bridge

`cmake/GxSdk.cmake` adds `galaxy_native_gx_sdk`, linked to the generated patched
Petari headers, actual SDK attribute, texture, geometry, transform, light, indirect, TEV and pixel
state emitters, and the independent GX decoder. Patch 0036
routes both `GXVert.h` application inlines and `GXRegs.h` SDK macros through the
same typed writer under `GALAXY_NATIVE_GX`. It also implements the native register
field setter: upstream's non-Metrowerks `FAST_GPFLAGSET` is empty. No MMIO object
or native pointer truncated to a GX address is used by this target.

This is not a game-ready SDK or renderer. The actual SDK dirty dispatcher supports
bits `0x1fffff1f`; reserved dirty state fails before emitting a draw.
[Patch 0041 state contracts](native_gx_state.md) describe its typed matrix/light
writers, packed colors, and CharWriter integration.
`GXBegin`, display-list operations, `GXFlush`, and the XF-flush/save-context
`GXSetMisc` tokens are the bounded native entrypoints. Texture APIs are described in [the texture boundary](native_gx_texture.md). SDK
implementations outside these modules are not linked. There is no successful generic fallback for omitted functions.
The constructor establishes a cache with flush disabled and display-list context
saving enabled. First binding initializes the texture regions and register IDs;
it does not implement full `GXInit` hardware defaults.

## Sources and representation

Create one `NativeGx` on the rendering thread, then use `NativeGxBinding` around
SDK calls. Only one process-wide binding exists; sink callbacks may not call SDK
functions, register/release sources, or mutate referenced data. Texture region
callbacks may inspect pure object getters as documented in the texture boundary. Binding destruction
preserves that context's SDK cache. Destroy the binding before its context.
The eight CPU-only light initializers need no binding and may prepare
independent objects on a loading worker; texture, palette and region
initializers may too while a binding exists (see the texture boundary). Null objects throw before accessing
renderer state. Light uploads and other command writers still require the GX
owner; scene-light startup uses Petari's main-thread task dispatcher.
Unbound writers are programming errors and terminate. Call `finish()` at explicit
submission boundaries and check `error()`; discard a failed context. C writers
latch exceptions instead of unwinding across C. Decoder failures retain their
specific error in `decoder_status()`. Every mutating SDK entrypoint checks
binding/reentry before touching the cache; the first effective failure is retained
across native, registry and decoder errors. Ending a failed recording still restores
the saved SDK context and clears recording state. The first failure's name and call stack go
to stderr, so a player's log can identify it. Players' builds call
`forgive_bad_sources`: invalid, missing and wrongly encoded sources are then reported
once and the call skipped, not latched, because real GX reads any memory. The game
does load texture objects whose source it has just freed, and that must not end it.

Before `GXSetArray`, the allocation owner must retain a `NativeSource` from
`register_source(pointer, byte_length, encoding)`. Registrations borrow memory;
they never free it. Releasing the handle removes the range.
`share_source`/`share_bound_source` share a read-only lease only for a live
registration with the same base and encoding whose extent covers the request
(Mario's models read prefixes of one model's matrix buffers). The registry retains weak cache entries; the last
owner removes both the range and cache entry. Ordinary overlapping registrations
remain rejected. No allocation header
or arbitrary pointer is probed to infer a length. Keep the memory alive until the
handle is released. SDK calls remain on the GX owner. A worker may retire a
lease: registry lookups are synchronized per call, and retirement on any thread
other than the decoder waits until no draw callback or in-place display-list
parse holds a borrowed view. Draw sinks must use host allocation inside that
borrow. A reentrant release on the
owner during a command callback still latches an error; worker retirement of an
unrelated source does not invalidate the command stream.

Typed source copies serialize complete native words once and handle partial
leading/trailing words separately. Arbitrary bounded byte spans retain their
canonical big-endian representation, including signed zero and NaN payloads.

- `canonical_big_endian`: original GX array, palette, tiled texture or display-list
  bytes. Byte colors and byte arrays use this representation too.
- `native_u16`: homogeneous native signed/unsigned 16-bit component storage.
- `native_u32`: homogeneous native 32-bit words.
- `native_f32`: homogeneous IEEE binary32 native float storage. Each word is
  serialized to canonical big-endian bytes when read, preserving its bits.

The registration covers the complete owned range; `GXSetArray` may bind an
interior component-aligned pointer. Stride is still the SDK's byte stride. All
actual reads are checked against the registered extent, including index-derived
reads. Overlapping registrations are rejected even if their encodings agree.
Mixed structs cannot be declared once as bytes and again as floats: callers need
separate typed arrays/canonical scratch storage, or a future explicit field-view
API. Neither VAT state nor pointer origin establishes byte order.

A native-address range index resolves registered interiors and overlaps without
scanning the token map. Registration and retirement update both indexes under
the same source lock; native addresses never replace the decoder tokens.

Retain stable registrations across frames. Same-address mutations become visible
to later synchronous draws; a sink must own its vertex/state/texture snapshots
before returning. Retaining a raw callback view or a source address is insufficient.
Palette loads use the decoder's immutable generations, including repeated loads
from one address in one frame.

## Display lists and lifetime

`GXBeginDisplayList` accepts an explicit destination and capacity and first flushes
pending supported dirty state to the immediate stream. Writers then record canonical bytes
without executing them. `GXEndDisplayList` flushes pending supported dirty state into the
recording, pads to a nonzero 32-byte count within that capacity and restores the saved SDK cache when save-context was enabled, retaining
`cpEnable` as upstream does. Save-context off leaves the SDK cache changes intact.
Configure `GX_MT_DL_SAVE_CONTEXT` before beginning a recording; this stage rejects
that configuration entrypoint during recording and still restores recording state.
Overflow returns zero, restores recording state, and permanently fails the context.
The caller owns destination capacity and lifetime. Recording itself does not
validate a complete command stream; playback rejects truncated/invalid commands.

A direct `GXCallDisplayList(pointer, nbytes)` may borrow an unregistered canonical
span for that synchronous call. `Decoder::call_display_list` snapshots it before
callbacks, charges the outer 9-byte call plus source bytes, counts the outer list
at depth one, and shares the nested-list parsing/work limits. Such direct calls
consume no registry tokens. A registered list uses its token and the same decoder;
canonical registered list memory is parsed in place under a borrow, so draws name
the source bytes.

A list call recorded inside another list requires an explicit live canonical
registration (except a zero-byte call). The owner must retain that source handle
and memory through every later playback. Releasing it makes subsequent playback
fail, rather than aliasing a reused address. A list containing token commands is
scoped to its originating context; it cannot be moved to a new context/epoch.
Changing save-context does not copy or extend source lifetimes.

## Bounded first-stage limits

Defaults permit 16384 live ranges, 128 MiB of registered borrowed sources, and
16 MiB recording capacity. The castle garden after Bowser's attack holds just over
4096 ranges (about 23 MB), the previous default. The decoder separately bounds
command bytes, expanded lists, commands and nesting. Sink snapshot retention needs
its own aggregate budget; registry accounting is not total renderer memory
accounting.

Tokens are 32-byte aligned and allocated best-fit from released ranges, which are
coalesced, before the arena end advances; a range released at the end lowers it.
Exhaustion therefore depends on live ranges, not on how many were registered over
a session, and remains deterministic and latching. Reuse is safe for these reasons:
- Releasing a source on the owner thread first decodes or drains staged work that
  may name it.
- A writable texture range returns to the free list only after its release notice
  has been posted to the renderer, so a resident copy made through the reused
  token cannot be released by that notice.
- Every registration and reported write takes a registry-wide unique generation,
  so texture and geometry caches keyed by a token or native pointer always recheck
  a new source.

A display list that still embeds the token of a released source would now read
whatever is registered there later, instead of failing; that is a lifetime bug in
its owner, as on the console. Replacing a context still requires rebuilding its
token-bearing lists and clearing renderer caches or including a separate epoch key.

## Remaining integration seams

- Native game array owners need explicit bounds, representation, and lifetime.
  Existing `GXSetArray` signatures cannot supply these by themselves.
- GD/J3DGD command builders embed addresses separately from GX SDK writers. Their
  bounded canonical construction and address resolution still need patches.
- Texture/font/archive owners still need to retain explicit image/TLUT source
  registrations. Patch 0040 supplies the shared native object ABI and SDK texture
  emission, without implementing those resource owners or a copy/preload engine.
- Hardware initialization, FIFO synchronization, copy/preload engines and remaining
  SDK modules are not integrated. The state bridge and actual CharWriter capture
  do not establish renderer or gameplay correctness.

Primary inputs are pinned Petari `470e9cea4476` GX headers and SDK emitters,
`GXFifo.c` confirms the RMGE01 end-time `GXGetCPUFifo`/`GXFlush` path.
The [GX manual](https://www.davidgf.net/downloads/gcwii/gx.pdf), section 4.6.3,
also specifies flushing lazy state at display-list boundaries. These inputs join
the independent GX core. No predecessor port implementation was used.

Draw-done callbacks run on the GX owner thread only after the borrowed GPU
completion backend retires preceding work. Draw-sync callbacks with an EFB peek
backend are deferred against a snapshot of EFB depth and colour taken at their
token and run at a
completion wait or display copy one frame later, in token order; in worker mode
they wait at least two frames, and up to six while the backend reports the
snapshot not yet readable, so peeks never wait for queued GPU work. The game
only reads their results on later frames: GXPeekZ for the pointer and talk
targets, GXPeekARGB for the alpha that bright light sources write where they are
visible. Before a scene is destroyed, patch 0180 runs every deferred callback
(`galaxy_gx_complete_draw_syncs`): the console delivered them within their frame,
and the next scene reuses the scene token range, so a late callback would reach
its new owner before that scene has a camera.
GXPeekARGB applies the GXPokeAlphaRead mode to the stored alpha.
GXPixModeSync and GXTexModeSync order GPU work only and never wait. An absent backend or failed wait never reports
completion.

## Staging and the GX worker

FIFO writes are staged and decoded at the next operation that observes decoder
state or ordering (`finish`, copies, clears, EFB reads, completion waits,
display-list recording or unregistered list calls), or when 64 KiB accumulate;
draws therefore read their sources when decoded, as the GPU does. Releasing a
source on the owner thread first decodes staged commands that may name it, and
the first error stays first. Cache stores and flushes are reported through
`platform::cpu_write_report`; they advance the generation of overlapping sources,
which `MemoryArrayView::generation` exposes to source-content caches.

`start_worker` moves decoding and every backend call to one decode thread that
the caller prepares (for GLES: making the context current there); SDK calls then
only stage bytes, and staged work is queued in order with at most 256 pending
jobs. Completion waits, EFB reads, decoder-state reads and owner-thread source
releases drain the queue. Decoder failures are latched asynchronously. In worker
mode a completion wait clears GX watchdog requests raised before or while it
drained, because queued decoding and shader builds delay staging and the wait
and count against that timer; hung GPU work still fails through the backend's
bounded fence waits. `stop_worker` drains
and returns decoding to the owner thread. Display-list recording
cannot invoke these direct synchronization services. Native GL submission has no
memory-mapped console FIFO: GXGetCPUFifo returns false, and FIFO pointer/breakpoint
queries reject. Breakpoints cannot be enabled; disabling one is idempotent.

GXCopyTex passes the destination's GX token to `copy_texture_resident`; the
default backend implementation keeps CPU semantics. Unregistering a writable
lease queues its token range, which the next `finish` reports through
`release_resident` so backends can drop GPU-resident copies of dead memory.

## Host bloom

`set_bloom_backend` lets the game's bloom (`BloomEffect`, patch
`0163-native-host-bloom`) replace its nine EFB copies and full-screen passes with
`EfbBloomBackend` calls (`efb_bloom.hpp`). Begin and end are ordered after the
commands staged before them, pair strictly and cannot nest; the backend cannot
change while a bloom is open. Without a backend the patch keeps the original
GX passes. The patch still issues the GX state the original passes leave behind
(copy filter and clear, TEV, texture generation, indexed texture matrices,
material colour, blend mode and the last loaded texture), so later draws see
the same state; only the EFB colour and the effect's scratch textures differ.
The effect's `ImageEffectLocalUtil::capture` flag is JUTTexture's half-scale
(mipmap) copy, not a clear.
