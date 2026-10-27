#pragma once
namespace galaxy::gx {
class GpuCompletionBackend {
public:
    virtual ~GpuCompletionBackend() = default;
    // Return only after all previously submitted GPU work has completed.
    virtual void wait_until_idle() = 0;
};
}
