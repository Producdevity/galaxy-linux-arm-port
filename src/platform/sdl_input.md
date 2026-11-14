# SDL controller input

The native SDL backend reads `starlet::host::Controllers`, which applies the
controller mapping supplied by the firmware and PortMaster, opens the first
controller with a mapping and logs each controller (Starlet's `src/host/host.md`).
It supplies channel zero as a Remote/Nunchuk pair and reports other channels
disconnected. Sampling and hotplug
handling stay on the application's input owner thread.

Face buttons are read by their printed labels in the Nintendo layout these
handhelds use: A on the right, B below, X above, Y on the left. SDL names buttons
by their place in the Xbox layout, and the firmware mappings follow it (with
KNULLI's and muOS's default maps, the right button is SDL B), so label A reads SDL
B, label B SDL A, label X SDL Y and label Y SDL X. A firmware setting that swaps
the face buttons swaps them in the game too.

A and the right shoulder are Remote A; B is Remote B, so is the right trigger
once a right stick has moved, so the right thumb can keep aiming while holding or
firing. Y is C, the left shoulder Z, Start plus, and Back recenters
the pointer and, held, fast-forwards or skips cutscenes (`cutscene_skip.md`); the
game reads minus only in "any button" checks.
`options.txt` (`port_options.md`) can move Remote A and B, the shake, C and Z to
any of A, B, X, Y, the shoulders and the triggers. The triggers keep their
pointer and camera roles, so a control on a trigger acts only while no D-pad
direction is held, and on the right trigger only once a right stick has moved,
as B does by default. The left
trigger slows the pointer, and the pause menu's Pointer Speed scales it
(`native_system.md`). The D-pad is the Remote's D-pad, which the game reads
for camera turns and first-person view. The right trigger plus the D-pad moves the
pointer on every device: PortMaster's ANALOG_STICKS can be wrong, and a device that
reports a stick it lacks must still reach the file select. For the same reason a
right stick only counts once it has moved, and until then the right trigger is not
B.

The game's pointer screens that stop Mario (patch 0200: file select, star select,
pause, yes/no, the storybook, the dome's galaxy map, launchers) take the left stick
as the pointer too, added to the right stick and kept within the right stick's
range. There the left stick reaches the game only as the pointer: the star list,
storybook and Mii pages would otherwise also turn on the same push, and the D-pad
still turns them. Until a right stick has moved, those screens also aim with the
D-pad without the trigger, and D-pad presses still reach the game. With ANALOG_STICKS at zero the D-pad moves Mario and the left trigger
turns it into the camera.
Settings can exchange each side's shoulder and trigger buttons; the right trigger
stays the pointer modifier. `swap_l` exchanges the left pair before the controls are
mapped; `swap_r` changes the default map, so R1 is B and R2 is A. X shakes the Remote: Petari's WPadHVSwing
reports a swing while the acceleration is at least 1 g from its value 20 samples
(100 ms) earlier, and Mario spins on its rising edge. A press steps the Remote's
X acceleration by 1.5 g, holds it for 100 ms and eases back over 190 ms, slower
than a swing reads, so each press is exactly one swing. Successive presses
alternate direction, so a press during the ease-back also steps by more than 1
g. Remote buttons 1 and 2 are left unmapped; the game only reads them in "any
button" checks and a 1+2 combination. The left stick has a deadzone and bounded
circular range; on stickless devices the D-pad supplies movement when that stick
is neutral. The right stick moves a persistent virtual pointer. Physical input
is observed once per native poll; samples expose that cached observation.
Pointer integration is capped at50ms per observation, so a newly seen direction
cannot move through backfilled history. The virtual IR pair inverts
KPAD's1024x768 normalization and current sensor-height scaling, keeping
normalized screen corners reachable with the correct vertical polarity. Gravity
stays neutral apart from the shake. Petari patch 0189 steers the Star Ball and
the Ray, the game's tilt controls, with the Nunchuk stick instead.

The host ASan/UBSan fixture uses SDL virtual-controller APIs to check
simultaneous A+B, movement/diagonal bounds, pointer modification/clamping, one
swing per spin press through the original KPAD, and disconnection without
video/audio. Older runtimes or builds without virtual joysticks skip that
fixture. The production backend uses SDL 2.0.9 APIs; firmware SDL is neither
replaced nor bundled. On macOS, CTest points DYLD_FALLBACK_LIBRARY_PATH at the
SDL2 library's directory, because Homebrew's sdl2-compat loads SDL3 from there.

On muOS SP the inherited mapping identifies muOS-Keys and physical SDL-A
arrives as native WPAD_BUTTON_A. Pointer direction/feel, all physical controls,
menu transitions and gameplay motion still require game-level validation. The
host fixture additionally drives SDL input through original KPAD to check
centering, corners, sensor-height changes and a500ms polling stall.

Guide belongs to the settings overlay (`overlay.hpp`) in builds that include it: the game
never reads Guide, and reads neutral input while the menu is open or draining held buttons.
The menu's HOME action presses Home for 100 ms once it has closed. Builds without the overlay
(`PORT_HAS_OVERLAY` undefined) pass Guide to the game as Home.
