# Native system settings and CPU coherence

The port selects stereo and progressive NTSC on both discs. The application
chooses the TV aspect setting, 4:3 or 16:9, before boot; in 16:9 the game uses its
own widescreen camera, layouts and effects and renders them anamorphically into
the same 640x456 EFB, which presentation then widens. These are settings inside
the application; the firmware's display and volume settings stay as they are.

A shape between the two (`display=` in `port_options.md`) uses the game's 16:9
setting at that shape. In 16:9 the game's screen is 832 units across, of 456 down,
against 608 in 4:3. `set_wide_screen_width` replaces the 832 with the shape's own
width in square units, such as 684 for 3:2, and Petari patch 0205 returns it from
`MR::getScreenWidth`. The game's widescreen code already takes the pointer's
range, layout positions, screen projections, 2D particles, wipes and captures
from that width. Layouts span the whole screen: NW4R shrinks the panes marked for
location adjustment by the layouts' 608 units over the screen's width, so they keep
their shape, while unmarked backgrounds stretch to fill it. The patch replaces the
constants 16:9 assumes:
- the camera's aspect becomes the screen's width over its height, so the 3D view
  widens;
- location adjustment shrinks marked panes by 608 over the width (0.75 in 16:9);
- the blur effect scales its vertical radius by the width over 608 (1.333 in
  16:9);
- the 16:9 movies span the screen's width and are letterboxed.
The game's own 16:9 keeps its constants. In 4:3 the patch letterboxes the movies
too: the Wii cropped their sides there. The EFB stays 640x456, and presentation
shows it at the shape. The native HOME menu narrows its characters to match.

One build plays the USA and PAL discs. `find_languages` reads which it has from
`gamedata/files`: an `EuEnglish` folder means PAL, and that disc's `Eu*` folders
are its languages. Petari patch 0203 then picks the game's PAL language row, whose
codes name those folders. The game code otherwise stays RMGE01: Petari's other
PAL differences are three small fixes that don't depend on disc data
(`ScenarioSelectLayout`, `ShockWaveGenerator`, and the PAL60 notice, which needs
a 50 Hz console). PAL's 50 Hz mode isn't used, so that disc plays at 60 Hz too.

Port settings live in `settings.txt` in the save directory, outside the NAND
tree, and are read before boot. Star Bit reach: level 1 is the original game;
levels 2 to 4 let the pointer collect a Star Bit within 1.5, 2 or 3 times its
screen radius, at any depth; level 5 collects every Star Bit on screen. All
levels apply only while the game lets the pointer point (most cutscenes do not)
and only to Star Bits it would let the pointer collect at that moment. Pointer
speed: levels 1 to 5 move the pointer at 0.5, 0.7, 1, 1.4 and 2 times the
port's speed (`sdl_input.cpp`), 3 by default. The pause menu's Options screen
(Petari patches 0196 and 0206) changes both; each change is written at once.

Patch 0206 fits the pause menu's buttons and the Options screen to the layout.
The pause menu's two buttons shrink to 0.8 and stack with an Options button in
three equal slots between the title band and the counters. Extra buttons are
the comet retry layout's upper button on its own, the same pill the pause menu
uses, with text room for the longest label. The Options list stacks Star Bit
Reach, Pointer Speed, Language and Back in four slots, with the counters put
away. A setting's page shows its name and current step in the title band, five
large stars in the middle and Back in the last slot.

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
