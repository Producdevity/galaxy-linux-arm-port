#pragma once
namespace galaxy::gx {
// Safe from a native alarm callback; the GX owner observes it at completion.
void request_gpu_abort() noexcept;
class GpuCompletionBackend {
public:
    virtual ~GpuCompletionBackend() = default;
    // Return only after all previously submitted GPU work has completed.
    virtual void wait_until_idle() = 0;
};
}
