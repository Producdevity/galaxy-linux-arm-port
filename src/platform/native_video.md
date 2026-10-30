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

Game logic advances once per retrace. MainLoopFramework renders only every
`GALAXY_RENDER_INTERVAL`-th frame (CMake cache, 1 or 2, default 2): frames between
renders run update and animation but issue no scene drawing, EFB clear or display
copy, and the VI keeps showing the last copied XFB. The H700's Mali-G31 cannot draw
full scenes within one 16.7 ms retrace, so the default keeps game speed exact at
29.97 presented frames per second instead of slowing the game with the renderer.
A render frame may overrun its retrace as long as it and the following
logic-only frame fit in two. Frames that start late keep the retrace schedule
instead of dropping retraces: the next frames start at once, and a late frame
due to render runs logic only, at most once per rendered frame, so game speed
stays exact and the overrun shows as one frame held longer. More than four
retraces behind (loading stalls), the schedule restarts instead of
fast-forwarding. Scenario-select star models clear their J3D draw buffers
before entering, since only a drawn frame would clear them.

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
mode metadata. Other television standards fail explicitly.

Host sanitizers and H700 tests cover clocks, counter wrap, callback/queue order,
coalescing and deferred state. H700 paced 60 retraces in 1.001092 seconds. These
are scheduling tests; they do not establish physical presentation or gameplay FPS.

Analog trap-filter requests are retained with VI configuration metadata; digital
handheld output does not require analog television filtering. Firmware owns
handheld idle dimming and sleep. Wii VI dimming is unavailable (previous-enabled
state false, no countdown/UINT32_MAX), so the game's Wii-specific screensaver
audio attenuation never triggers merely because this service is absent. These
requests do not change firmware brightness, sleep settings or audio volume.
