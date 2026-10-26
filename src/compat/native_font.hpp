#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <nw4r/ut/fontResourceFormat.h>
#include <vector>

namespace galaxy::compat {

// Copies of ResFont share this metadata; neither attachment owns the source
// bytes.
class NativeFontData {
  public:
    NativeFontData(const void* resource, std::size_t size);
    NativeFontData(const NativeFontData&) = delete;
    NativeFontData& operator=(const NativeFontData&) = delete;
    nw4r::ut::FontInformation* information() noexcept { return &information_; }

  private:
    nw4r::ut::FontInformation information_{};
    nw4r::ut::FontTextureGlyph glyphs_{};
    std::vector<nw4r::ut::FontWidth> widths_;
    std::vector<std::vector<nw4r::ut::CharWidths>> width_values_;
    std::vector<nw4r::ut::FontCodeMap> maps_;
    std::vector<std::vector<std::uint16_t>> map_words_;
};

std::shared_ptr<NativeFontData> attach_native_font(const void* resource, std::size_t size);

} // namespace galaxy::compat
