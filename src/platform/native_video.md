# Native VI scheduling

The frontend starts one borrowed VideoBackend before Petari calls VIInit, and
stops it before releasing the backend or framebuffer storage. VI mutations, retrace
callbacks and presentation stay on that thread. TV-format, DTV, dimming-count and
scan-mode queries read an atomic snapshot from any thread. Scan mode changes only
when flushed configuration latches at retrace. Consumers quiesce before shutdown. The backend supplies monotonic
time, absolute waits and the display operation; the default clock uses steady_clock.

NTSC retraces use the exact 60000/1001 rate. The public u32 counter follows elapsed
time and wraps naturally. Dispatch coalesces elapsed fields after a stall; it does
not replay old presentations. MainLoop's empty-queue wait pumps VI on the owner
thread, and its tick-duration path also pumps callbacks. This keeps callback GPU
work on the context thread without blocking forever on an undelivered callback.

Game logic advances once per retrace. Frames draw at a steady cadence of one
drawn frame per 1 to 4 retraces, chosen by RenderPacer (`render_pacing.hpp`):
the shortest interval whose averaged costs fit, a drawn frame plus the
logic-only frames after it, measured as busy time before each retrace wait. A
logic-only frame issues no scene drawing, EFB clear or display copy, so the VI
keeps showing the last copied XFB. A longer interval takes effect at once; a
shorter one needs a second of headroom, and twice that if the previous
shortening was soon undone. One stall moves the averages by at most an eighth.
A frame that starts a retrace or more behind its schedule skips drawing even at
its turn, so game speed holds, but every fourth frame draws: below 14.99
presented frames per second the game slows instead. `GALAXY_RENDER_INTERVAL`
(CMake cache, 1 or 2, default 1) is the shortest interval; 2 caps presentation
at 29.97 frames per second. Late frames keep the retrace schedule instead of dropping retraces, so
the frames after a late one start at once. More than four retraces behind
(loading stalls), the schedule restarts instead of fast-forwarding.
While Select fast-forwards a cutscene, up to three extra logic-only frames run
before each frame that waits; they sit outside the cadence and the averages, and
the schedule restarts after them (`cutscene_skip.md`).
Scenario-select star models clear their J3D draw buffers before entering, since
only a drawn frame would clear them. Work that only feeds drawing (view matrices
of actors using LiveActor's calcViewAndEntry, models' material display lists, patch
0184) runs only in the frame before one that may draw. Actors that override
calcViewAndEntry, such as Mario with buffers swapped every frame, still run it every
frame. A frame after skipped preparation
does not draw, even when the interval has just shortened. Loader-thread calls
always run it.

A drawn frame does not wait for its GX work at its end (patch 0186). The decoder
finishes it during the retrace wait and the next frame's movement, as the console's
GPU drew while the CPU computed the next state; MainLoopFramework::completeDrawDone
waits before that next frame animates or draws. Releasing a GX source drains the
decoder first, and scene changes complete draw syncs before destroying a scene.
The frame's XFB becomes the one retraces show only after that wait (patch 0197):
a retrace that came earlier, such as one the XFB exchange waits for during a slow
frame, would show the buffer before its display copy, three frames old.

Before sleeping, VIWaitForRetrace runs the registered idle work on the owner
thread until it reports nothing left or the retrace is due. A producer on another
thread signals after queueing idle work; the default backend wait then returns
early, so the work starts within the current retrace instead of the next frame.
Patch 0177 registers the main-thread executor here. Idle work that overruns the
deadline delays the frame like any other late frame.

Configuration, black state and framebuffer selection are copied at VIFlush and
latched after the pre-retrace callback, before presentation and the post callback.
VIGetNextFrameBuffer reports the flushed selection. Current/next framebuffer
pointers are borrowed; the caller keeps them valid until retired and unbound.
The initial RMGE01 backend admits NTSC interlaced, double-strike and progressive
mode metadata. Other television standards fail with an error.

Host sanitizers and H700 tests cover clocks, counter wrap, callback/queue order,
coalescing and deferred state. H700 paced 60 retraces in 1.001092 seconds. These
are scheduling tests.

Analog trap-filter requests are retained with VI configuration metadata; digital
handheld output does not require analog television filtering. Firmware owns
handheld idle dimming and sleep. Wii VI dimming is unavailable (previous-enabled
state false, no countdown/UINT32_MAX), so the game's Wii-specific screensaver
audio attenuation never triggers merely because this service is absent. These
requests do not change firmware brightness, sleep settings or audio volume.
