# SDL controller input

The native SDL backend uses the controller mapping supplied by the firmware and
PortMaster. It opens the first recognized controller, supplies channel zero as a
Remote/Nunchuk pair, and reports other channels disconnected. Sampling and hotplug
handling stay on the application's input owner thread.

SDL A/B map to Remote A/B, shoulders to C/Z, Start/Back to plus/minus, Guide to
Home, and X/Y to 1/2. The left stick has a deadzone and bounded circular range;
the D-pad supplies movement when that stick is neutral. The right stick moves a
persistent virtual pointer. Physical input is observed once per native poll;
samples expose that cached observation. Pointer integration is capped at50ms
per observation, so a newly seen direction cannot move through backfilled history.
The virtual IR pair inverts KPAD's1024x768 normalization and current sensor-height
scaling, keeping normalized screen corners reachable with the correct vertical
polarity. Holding the right trigger routes the D-pad to the
pointer instead of movement, allowing pointer use on the SP. Gravity stays
neutral; spin, tilt and other motion gestures are not implemented here.

The host ASan/UBSan fixture uses actual SDL virtual-controller APIs to check
simultaneous A+B, movement/diagonal bounds, pointer modification/clamping and
disconnection without video/audio. Older runtimes or builds without virtual
joysticks skip that fixture explicitly. The production backend uses SDL 2.0.9
APIs; firmware SDL is neither replaced nor bundled. Homebrew sdl2-compat host
checks need its SDL3 library discoverable, for example with
DYLD_LIBRARY_PATH=/opt/homebrew/lib.

On muOS SP the actual inherited mapping identifies muOS-Keys and physical SDL-A
arrives as native WPAD_BUTTON_A. Pointer direction/feel, all physical controls,
menu transitions and gameplay motion still require game-level validation. The
host fixture additionally drives actual SDL input through original KPAD to check
centering, corners, sensor-height changes and a500ms polling stall.
