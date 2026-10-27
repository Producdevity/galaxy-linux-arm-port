#pragma once

#include <cstdint>

namespace galaxy::gx {
class EfbDepthBackend {
public:
    virtual ~EfbDepthBackend() = default;
    // Synchronous D24 read after prior draws; native EFB coordinates start at top-left.
    virtual std::uint32_t peek_depth(int x, int y) = 0;
};
} // namespace galaxy::gx
