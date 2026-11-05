# Native system settings and CPU coherence

The port selects stereo and progressive NTSC on both discs. The application
chooses the TV aspect setting, 4:3 or 16:9, before boot; in 16:9 the game uses its
own widescreen camera, layouts and effects and renders them anamorphically into
the same 640x456 EFB, which presentation then widens. These are application
settings; they do not modify firmware display or volume.

One build plays the USA and PAL discs. `find_languages` reads which it has from
`gamedata/files`: an `EuEnglish` folder means PAL, and that disc's `Eu*` folders
are its languages. Petari patch 0203 then picks the game's PAL language row, whose
codes name those folders. The game code otherwise stays RMGE01: Petari's other
PAL differences are three small fixes that don't depend on disc data
(`ScenarioSelectLayout`, `ShockWaveGenerator`, and the PAL60 notice, which needs
a 50 Hz console). PAL's 50 Hz mode isn't used, so that disc plays at 60 Hz too.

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
