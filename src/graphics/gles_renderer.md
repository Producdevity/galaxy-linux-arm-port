# GLES integration

Build with `GALAXY_GLES=ON` and the target's GLES3.1 headers/library. The frontend
owns SDL and keeps the same context current on the constructing thread through
renderer destruction. The renderer owns a640x456 RGBA8/D24 EFB and presents it to
the drawable. It currently accepts only the explicit `plan_gles_draw` domain;
original RGBA6/dither/depth, GX copy side effects and game presentation are pending.

Texture reuse compares owned RGBA content and dimensions, then applies current
sampler state. It never treats an address as an immutable resource generation.
Eight map slots retain at most the configured texture payload budget; program
retention is capped separately. These limits exclude driver/compiler internals,
in-flight allocations and CPU packet storage, so they are not whole-device RAM
acceptance. A previous-frame fence is retired at presentation; the frontend must
present regularly and bound submitted work per frame.

Pixel transfers reset row/skip/PBO state; consumed units unbind sampler objects.
Any failure after GL mutation permanently disables further renderer operations
except stats/destruction. The driver state cannot reliably be rolled back.
Validation failures before mutation remain recoverable.

Boundary tests use a fake dispatch to exercise failure/ownership/state contracts.
They build when GLES headers are available, without linking a real GL library.
Actual H700 GPU validation separately compared nine textured gradient cases,
including same-address mutation, prior snapshots, filtering, scaling, scissor
and alpha rejection. This establishes candidate CPU/GPU consistency, not original
GX precision, complete game rendering or performance.
