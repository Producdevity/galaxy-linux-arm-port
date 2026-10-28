#pragma once
namespace galaxy::gx {
// Safe from a native alarm callback; the GX owner observes it at completion.
void request_gpu_abort() noexcept;
class GpuCompletionBackend {
public:
    virtual ~GpuCompletionBackend() = default;
    // Return once no CPU-visible result of previously submitted work is pending:
    // a backend keeping every result GPU-resident may return after submission.
    virtual void wait_until_idle() = 0;
};
}
