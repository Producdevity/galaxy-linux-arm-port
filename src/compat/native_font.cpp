#include "compat/native_font.hpp"
#include "assets/brfnt.hpp"
#include "compat/native_heap.hpp"
#include <JSystem/JKernel/JKRHeap.hpp>
#include <utility>

namespace galaxy::compat {
namespace {
nw4r::ut::CharWidths native_widths(assets::BrfntWidths value) { return {value.left, value.glyph_width, value.advance}; }
} // namespace
NativeFontData::NativeFontData(const void* resource, std::size_t size) {
    assets::BrfntView font(assets::ByteView(resource, size));
    const auto& g = font.glyphs;
    glyphs_ = {g.cell_width, g.cell_height, g.baseline, g.max_width, g.sheet_size, g.sheet_count,
               g.format,     g.columns,     g.rows,     g.width,     g.height,     const_cast<u8*>(g.sheets.data())};
    widths_.resize(font.widths.size());
    width_values_.resize(font.widths.size());
    for (std::size_t i = 0; i < widths_.size(); ++i) {
        const auto& range = font.widths[i];
        auto& values = width_values_[i];
        values.reserve(range.widths.size());
        for (auto value : range.widths)
            values.push_back(native_widths(value));
        widths_[i] = {range.begin, range.end, i + 1 < widths_.size() ? &widths_[i + 1] : nullptr, values.data()};
    }
    maps_.resize(font.maps.size());
    map_words_.resize(font.maps.size());
    for (std::size_t i = 0; i < maps_.size(); ++i) {
        auto& map = font.maps[i];
        map_words_[i] = std::move(map.words);
        maps_[i] = {map.begin,           map.end, map.method, 0, i + 1 < maps_.size() ? &maps_[i + 1] : nullptr,
                    map_words_[i].data()};
    }
    information_ = {font.font_type,
                    font.linefeed,
                    font.alternate,
                    native_widths(font.default_widths),
                    font.encoding,
                    &glyphs_,
                    widths_.empty() ? nullptr : widths_.data(),
                    maps_.empty() ? nullptr : maps_.data(),
                    font.height,
                    font.width,
                    font.ascent,
                    {0}};
}
std::shared_ptr<NativeFontData> attach_native_font(const void* resource, std::size_t size) {
    auto* heap = JKRHeap::findFromRoot(const_cast<void*>(resource));
    HeapAllocationScope allocations(heap ? heap : JKRHeap::getCurrentHeap());
    return std::make_shared<NativeFontData>(resource, size);
}
} // namespace galaxy::compat
