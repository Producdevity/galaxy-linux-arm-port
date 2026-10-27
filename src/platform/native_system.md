# Native system settings and CPU coherence

The RMGE01 port currently selects English, stereo, progressive NTSC and 4:3.
These are application settings; they do not modify firmware display or volume.
The game keeps its original 640x456 EFB. Handheld presentation remains the
responsibility of the native display backend.

CPU cache-range requests validate spans and establish a full host memory fence.
The native GX path snapshots CPU data instead of submitting CPU addresses to
console DMA. These functions do not flush GPU work, finish a frame, invalidate a
GL texture or replace a GX completion fence. Locked-cache THP services remain
unsupported until the native decoder is integrated.
