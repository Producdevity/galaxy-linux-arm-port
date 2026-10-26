# Native clock

The native timebase uses the pinned SDK's 243 MHz bus / 4 frequency:
60,750,000 ticks per second. This is an emulated time unit, not a device clock
setting. Both SDK clock variables and native thread sleeps use that frequency.
`OSGetTick` returns the low 32 bits of `OSGetTime`.

Bootstrap samples host UTC wall time and CLOCK_MONOTONIC once. Wall time is
converted to ticks since 2000-01-01 using checked integer arithmetic. Subsequent
reads advance only from CLOCK_MONOTONIC: wall-clock corrections cannot change
frame deltas. The native system-time bias is zero; this port does not rebase the
timebase. Calendar fields are UTC and do not apply a local timezone conversion.
System suspend behavior follows the host monotonic clock.

`start_native_clock` must run once before game threads or timing calls. Reads
before initialization and arithmetic overflow fail explicitly. No host clock,
firmware frequency, scheduling priority or affinity is modified.

Patch 0028 removes only the PPC timebase reads and fixed-address bias functions
from Petari's OSTime.c. Its original calendar conversion is compiled and tested
against UTC dates, leap/century boundaries, fractions and a multi-century host
calendar comparison. Native tests also verify monotonic concurrent reads and
OS thread sleeps against an independent steady clock.

This module does not implement alarms, video retrace, audio timing or frame
pacing, and does not establish a gameplay or rendering rate.
