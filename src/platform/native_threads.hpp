#pragma once

#include <cstdint>

namespace galaxy::platform {

// OS calls serialize critical sections; they do not mask hardware interrupts or preempt host code.
// Cancelling or suspending a thread needs it to wait, yield or reach a checkpoint. Cancellation
// waits for the thread and aborts after five seconds; stop its producers before destroying the
// worker or anything it uses.
// OSSetThreadPriority rejects changes.
// Threads run on host stacks of at least 1 MiB; the console stack buffers stay caller-owned and may
// be freed once cancellation or join completes.

// Keeps cancellation pending through noexcept allocation and destruction. It is delivered at a
// later wait or checkpoint. Release required locks before cancel or join.
void begin_cancellation_deferral() noexcept;
void end_cancellation_deferral() noexcept;

class CancellationDeferral {
public:
    CancellationDeferral() noexcept;
    ~CancellationDeferral() noexcept;
    CancellationDeferral(const CancellationDeferral&) = delete;
    CancellationDeferral& operator=(const CancellationDeferral&) = delete;
};

// Call before starting timed waits, with the same frequency used by OSGetTime.
bool configure_thread_tick_frequency(std::uint64_t ticks_per_second) noexcept;

// Whether this thread owns an interrupt or scheduler scope.
bool thread_in_critical_section() noexcept;

// Cancellation and suspension point for long native loops.
void thread_checkpoint();

} // namespace galaxy::platform
