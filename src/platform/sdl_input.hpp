#pragma once
#include "platform/native_input.hpp"
#include "platform/port_options.hpp"
namespace galaxy::platform {
class SdlInput final : public InputBackend {
public:
    // analog_sticks is PortMaster's stick count; the D-pad moves Mario only with none. controls
    // maps the movable Wii controls to buttons; swap_left exchanges L1 and L2 before that.
    explicit SdlInput(int controller_index = -1, unsigned analog_sticks = 2,
                      const ControlMap& controls = ControlMap::defaults(), bool swap_left = false);
    ~SdlInput() override;
    void poll(std::uint64_t time_ns) override;
    void pointer_sensor_height(unsigned channel, float height) override;
    WPADFSStatus sample(unsigned channel, std::uint64_t time_ns) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
