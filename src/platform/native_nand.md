# Native save storage

The game's NAND calls come from `starlet::nand` (Starlet's `src/nand/nand.md`). NativeBoot starts
it on the application-owned save directory, `smg/saves`, so saves live in `saves/data` and the
game's temporary files in `saves/tmp`. `native_nand.cpp` passes the callbacks through Galaxy's
interrupt scope, as completions are interrupts on the console, defers thread cancellation while the
service holds its lock, and asserts that Petari's NAND layouts match Starlet's.
