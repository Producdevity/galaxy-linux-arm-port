#pragma once
#include "assets/byte_view.hpp"

namespace galaxy::assets {
struct TplTexture {
    std::uint16_t width = 0, height = 0, palette_entries = 0;
    std::uint32_t format = 0, palette_format = 0;
    ByteView image, palette;
};
// Views borrow the TPL file.
class Tpl {
public:
    explicit Tpl(ByteView resource);
    ByteView source;
    std::vector<TplTexture> textures;
};
} // namespace galaxy::assets
