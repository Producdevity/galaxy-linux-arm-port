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

WiiConnect24 is unavailable. The game-facing NWC24System returns the original
NWC24_ERR_DISABLED when opened, rejects send requests, and reports zero-byte
completed failure on status queries. It creates no console virtual-filesystem
work buffers or send thread. The original messenger treats this as a terminal
service error, rather than its retryable busy/in-progress states. No message is
accepted or transmitted. This does not provide a Wii Message Board replacement.
