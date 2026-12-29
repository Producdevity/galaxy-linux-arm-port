#pragma once
#include "platform/native_input.hpp"
#include "platform/port_options.hpp"
namespace galaxy::platform {
class SdlInput final : public InputBackend {
public:
    // The D-pad moves Mario only with no analog stick. swap_left exchanges L1 and L2 before
    // controls applies.
    explicit SdlInput(unsigned analog_sticks = 2, const ControlMap& controls = ControlMap::defaults(),
                      bool swap_left = false);
    ~SdlInput() override;
    // Capped by the sticks the controller's mapping binds.
    unsigned analog_sticks() const;
    void poll(std::uint64_t time_ns) override;
    void pointer_sensor_height(unsigned channel, float height) override;
    WPADFSStatus sample(unsigned channel, std::uint64_t time_ns) override;
    // For the next poll(). Off while the settings menu is open.
    void rumble(unsigned channel, bool enabled) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
