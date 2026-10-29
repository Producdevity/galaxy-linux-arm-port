#pragma once
#include <revolution/ai.h>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace galaxy::platform {
using AudioPull = void (*)(void*, std::int16_t*, std::size_t) noexcept;
class AudioBackend {
public:
    virtual ~AudioBackend() = default;
    // Native-endian S16 stereo L/R; callbacks are serial. configure/close drain
    // previous callbacks before returning. No callback after close returns.
    virtual void configure(unsigned sample_rate, AudioPull, void*) = 0;
    virtual void close() noexcept = 0;
};
class NativeAiBinding {
public:
    explicit NativeAiBinding(AudioBackend&);
    ~NativeAiBinding();
    NativeAiBinding(const NativeAiBinding&) = delete;
    NativeAiBinding& operator=(const NativeAiBinding&) = delete;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
struct AiStats {
    bool initialized, running, failed;
    unsigned rate_index;
    std::uint64_t frames, completions;
    // Transfers that found no newly programmed buffer, those that then replayed
    // the previous one, and the total time spent waiting.
    std::uint64_t waits, repeats, wait_us;
};
AiStats native_ai_stats();
// Call on the application owner after game audio consumers have quiesced and
// outside native critical sections. Stops and drains output before heap teardown.
void stop_native_ai() noexcept;
}
