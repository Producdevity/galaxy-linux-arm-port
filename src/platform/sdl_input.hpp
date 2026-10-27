#pragma once
#include "platform/native_input.hpp"
namespace galaxy::platform {
class SdlInput final : public InputBackend {
public:
    explicit SdlInput(int controller_index = -1);
    ~SdlInput() override;
    WPADFSStatus sample(unsigned channel, std::uint64_t time_ns) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
