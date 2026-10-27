# Native J3D matrix sources

J3D shape packets bind the current draw and normal matrix arrays before drawing.
Their GX source encoding is native float32; indexed matrix commands serialize
those values canonically. Counts come from the actual allocation, including the
single-matrix fallback. Repeated binds share registrations; slot/view swaps keep
each live allocation registered and observe subsequent matrix updates.

J3DMtxBuffer participates in JKRDisposer scene cleanup and owns its source leases.
Payload bookkeeping uses host memory. Explicit destruction or heap disposal
releases the leases; static fallback arrays share leases across matrix owners.
Binding refreshes against the current GX context. Registering sources happens at
the shape-packet draw boundary, rather than during worker-thread model loading.

Host sanitizer and SP CPU tests use actual J3D allocation/indexed-load functions,
two views/two slots, matrix mutation, shared fallback owners and three complete
scene disposal cycles. This establishes source ownership and upload behavior;
it does not establish full 3D rendering or transition safety for the whole game.
