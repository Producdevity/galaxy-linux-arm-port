# Native controller bridge

Petari's original KPAD code retains button edges/repeats, stick clamping,
acceleration processing and infrared filtering. A borrowed native backend supplies
raw core/Nunchuk states at 200 Hz. Gravity calibration is 100 raw units per g.
The bridge bounds catch-up history to the SDK's120 samples. Before emitting that
history, it configures the backend's current sensor height and observes physical
input once at the current poll time. A live SDL observation is not repeatedly
integrated at backdated timestamps. Primary KPAD sensor-height changes are cached
under InputAccess and delivered to the backend only by the owner. Reads return newest
processed samples first, as the game expects. Connection, sampling and info callbacks run on the application owner during
polling, after construction. Worker-issued DPD completion callbacks are deferred
to that owner; owner-issued DPD callbacks retain synchronous completion.

The backend must provide disconnected states for missing channels. No controller
is invented by this layer. The frontend's SDL adapter and handheld motion mappings
are still separate integration work. Tests use a deterministic raw-input backend;
they do not prove physical buttons or motion gameplay.

Registered game-heap allocators own bridge work storage. NativeBoot stops the
controller service before destroying those heaps. The binding and its borrowed
backend outlive NativeBoot. Firmware owns handheld sleep; the Bluetooth autosleep
request does not disconnect a virtual controller. Owner-issued rumble is forwarded immediately. Worker-issued rumble stores the
latest intent for the next owner poll; no backend or SDL call runs on a worker. Remote speakers are unavailable: enable/send requests return an error,
stream readiness is false, and no system audio setting is changed.

WPAD cached reads/configuration and primary KPAD initialization, reset and
parameter updates share `InputAccess`, backed by the native SDK critical-section
gate. KPAD reads on workers consume cached processed samples without polling the
backend. Direct polling and shutdown still require the binding owner. The sample
clock starts on the first owner poll, so worker initialization never calls the
backend or invents pre-poll sample history. A pending DPD callback returns BUSY
rather than being overwritten. Producers must be quiescent for teardown.

Host ASan/UBSan and TSan exercise worker initialization, cached/raw/processed
reads, deferred callbacks/output, concurrent configuration and owner polling,
as well as the existing real KPAD button/pointer/motion/history checks. Device
backend calls and callbacks assert owner-thread identity in those tests.
