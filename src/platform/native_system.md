# Native system settings and CPU coherence

The RMGE01 port selects English, stereo and progressive NTSC. The application
chooses the TV aspect setting, 4:3 or 16:9, before boot; in 16:9 the game uses its
own widescreen camera, layouts and effects and renders them anamorphically into
the same 640x456 EFB, which presentation then widens. These are application
settings; they do not modify firmware display or volume.

Port settings live in `settings.txt` in the save directory, outside the NAND
tree, and are read before boot. Star Bit reach is the only one: level 1 is the
original game; levels 2 to 4 let the pointer collect a Star Bit within 1.5, 2 or
3 times its screen radius, at any depth; level 5 collects every Star Bit on
screen. All levels apply only while the game lets the pointer point (most
cutscenes do not) and only to Star Bits it would let the pointer collect at that
moment. The pause menu's Options screen (Petari patch 0196) changes it; each
change is written at once.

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
