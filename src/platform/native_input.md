# Native controller bridge

Petari's original KPAD code retains button edges/repeats, stick clamping,
acceleration processing and infrared filtering. A borrowed native backend supplies
raw core/Nunchuk states at 200 Hz. Gravity calibration is 100 raw units per g.
The bridge bounds catch-up history to the SDK's 120 samples. Reads return newest
processed samples first, as the game expects. All callbacks stay on the owner
thread; connection callbacks are delivered during polling, after construction.

The backend must provide disconnected states for missing channels. No controller
is invented by this layer. The frontend's SDL adapter and handheld motion mappings
are still separate integration work. Tests use a deterministic raw-input backend;
they do not prove physical buttons or motion gameplay.

Registered game-heap allocators own bridge work storage. NativeBoot stops the
controller service before destroying those heaps. The binding and its borrowed
backend outlive NativeBoot. Firmware owns handheld sleep; the Bluetooth autosleep
request does not disconnect a virtual controller. Rumble is forwarded to the
backend. Remote speakers are unavailable: enable/send requests return an error,
stream readiness is false, and no system audio setting is changed.
