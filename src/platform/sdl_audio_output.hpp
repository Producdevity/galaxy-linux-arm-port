#pragma once
#include "platform/native_ai.hpp"
namespace galaxy::platform {
struct SdlAudioStats {
    unsigned sample_rate, peak;
    std::uint64_t device_frames, nonzero_samples;
    // Device requests that came over twice the buffer period after the previous one,
    // so the device most likely ran dry: an audible gap.
    std::uint64_t late_requests;
    unsigned buffer_frames; // The device buffer SDL granted.
};
// Uses the firmware SDL library and default audio route. Never changes system
// volume/mute/mixer settings. Create/destroy outside native critical sections.
class SdlAudioOutput final:public AudioBackend {
public:
    SdlAudioOutput();
    ~SdlAudioOutput();
    void configure(unsigned sample_rate,AudioPull,void*) override;
    void close() noexcept override;
    SdlAudioStats stats() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
