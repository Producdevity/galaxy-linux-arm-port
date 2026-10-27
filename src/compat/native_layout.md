# Native layouts

BRLYT/BRLAN/TPL readers produce bounded native metadata while preserving the
original resource bytes. Layouts retain borrowed TPL spans; their archive must
outlive the layout. `Layout::Draw` registers those spans through synchronous GX
capture and flush, then releases the leases. Captured packets own decoded pixels.

This connects ordinary layout drawing to GX without persistent dangling archive
pointers. Draw-scoped registrations consume the GX registry's monotonic token
space; resource-owner reuse remains necessary for sustained gameplay. Font-sheet
and dynamically replaced render-target ownership remain separate integration work.
