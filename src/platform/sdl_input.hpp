#pragma once
#include "platform/native_input.hpp"
namespace galaxy::platform {
class SdlInput final : public InputBackend {
public:
    explicit SdlInput(int controller_index = -1);
    ~SdlInput() override;
    void poll(std::uint64_t time_ns) override;
    void pointer_sensor_height(unsigned channel, float height) override;
    WPADFSStatus sample(unsigned channel, std::uint64_t time_ns) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
