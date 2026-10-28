# GLES integration

Build with `GALAXY_GLES=ON` and the target's GLES3.1 headers/library. The frontend
owns SDL and keeps the same context current on the constructing thread through
renderer destruction. The renderer owns a 640x456 RGBA8/D24 EFB and presents it to
the drawable. It accepts the explicit `plan_gles_draw` domain and the native
copy/presentation domains documented in `display_copy.md` and `texture_copy.md`.

The direct draw(state, command, memory) entry owns an owner-thread decoding cache.
It compares current source and palette bytes before reusing immutable mip levels;
the packet entry continues to accept caller-owned snapshots. The cache uses the
renderer texture byte/entry limits as a separate CPU budget (32 MiB/128 by
default), including retained metadata, source bytes and decoded levels. Sampler state and palette generations
are captured afresh. Its byte budget includes retained entry capacity and vector
payloads, excluding allocator overhead; packets may separately retain evicted data.

The renderer retains textures by owned RGBA content, dimensions and admitted sampler
state, so changing map slots does not force another upload. LRU eviction protects
every texture used by the current draw. Texture bytes and object counts are bounded
separately; program retention is also capped. Every draw validates its current
vertices, uniforms and canonical shader key. GLSL source is generated only on a
compiled-program cache miss; a warm cache never bypasses input validation. Projective
coordinates first use the original-vertex proof. If that is inconclusive, a
bounded homogeneous clipper checks the surviving polygons; offscreen singularities
cannot reject a valid visible projection. Visible zero-Q crossings and overflow
remain explicit errors. Neither cache assumes that an address
is an immutable resource generation. These limits exclude driver/compiler internals,
in-flight allocations and CPU packet storage, so they are not whole-device RAM
acceptance. A previous-frame fence is retired at presentation; the frontend must
present regularly and bound submitted work per frame.

Scalar uniforms are owned by each cached program. Only active locations with
changed byte values are uploaded; program changes retain their own values and
eviction discards the cache with the program. The owned transform buffer is
reuploaded only when its complete bytes change; it is rebound for every draw.
Geometry remains per draw. No shader arithmetic or ordering changes.
Host/SP dispatch checks cover changed/restored values and eviction. A muted
Mali-G31 comparison found identical pixels for 18 cached/forced-upload cases
(21,012,480 RGBA bytes), including visible color/transform changes. A repeated
256-draw fixture reduced buffer uploads from 768 to 512; this is not gameplay
FPS evidence.

Pixel transfers reset row/skip/PBO state; consumed units unbind sampler objects.
Any failure after GL mutation permanently disables further renderer operations
except stats/destruction. The driver state cannot reliably be rolled back.
Validation failures before mutation remain recoverable.

Boundary tests use a fake dispatch to exercise failure/ownership/state contracts.
They build when GLES headers are available, without linking a real GL library.
The cached command path additionally checks correct original/changed/restored
upload bytes, sampler variants, source-read failures, budgets and failure/thread
gates on host sanitizers and SP using fake GL dispatch. An alternating SP CPU
benchmark of 120 original strap-layout draws measured 27.1-27.5 ms/frame without
decoding reuse and 2.9-3.2 ms/frame with it, retaining 1,347,584 bytes. This excludes
GPU work, swap, simulation and full-game resource initialization; it is not a
measured gameplay FPS improvement.

Actual H700 GPU validation separately compared nine textured gradient cases,
including same-address mutation, prior snapshots, filtering, scaling, scissor
and alpha rejection. This establishes candidate CPU/GPU consistency, not original
GX precision, complete game rendering or performance.

A full constant untextured replacement may switch EFB formats in either direction.
The RGB8 direction additionally requires blending disabled and proven opaque TEV
output; that draw restores the backing alpha plane to 255. Partial or blended
draws cannot reinterpret an existing format.
