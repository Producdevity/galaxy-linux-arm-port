#include <Game/RhythmLib/AudChordInfo.hpp>
#include <Game/RhythmLib/AudMePlayer.hpp>
#include "assets/byte_view.hpp"
#include "compat/native_archive.hpp"
#include <climits>
#include <cstring>

namespace {
galaxy::assets::ByteView resource(const void* data) {
    const auto size = galaxy::compat::resolve_native_resource_size(data);
    if (!size) throw galaxy::assets::AssetError("rhythm resource requires an exact live resource/allocation");
    return {data, size};
}
}
bool AudChordTable::setChordTableResource(void* data) {
    try {
        const auto bytes = resource(data);
        if (bytes.be32(0) != 0 || bytes.be32(4) != 0x43495453) return false;
        const auto chord_count = bytes.be16(12), scale_count = bytes.be16(14);
        bytes.check(16, (std::size_t(chord_count) + scale_count) * 4);
        std::vector<AudChordData> chords(chord_count);
        std::vector<AudChordData*> chord_pointers(chord_count);
        std::vector<std::array<u8, 12>> up(scale_count), down(scale_count);
        std::vector<AudScaleData> scales(scale_count);
        std::vector<AudScaleData*> scale_pointers(scale_count);
        for (std::size_t i = 0; i < chord_count; ++i) {
            const auto span = bytes.subview(bytes.be32(16 + i * 4), 8);
            static_assert(sizeof(AudChordData) == 8);
            std::memcpy(&chords[i], span.data(), 8);
            chord_pointers[i] = &chords[i];
        }
        for (std::size_t i = 0; i < scale_count; ++i) {
            const auto at = bytes.be32(16 + chord_count * 4 + i * 4);
            const auto scale = bytes.subview(at, 8);
            const auto rising = bytes.subview(scale.be32(0), 12), falling = bytes.subview(scale.be32(4), 12);
            std::memcpy(up[i].data(), rising.data(), 12);
            std::memcpy(down[i].data(), falling.data(), 12);
            scales[i] = {up[i].data(), down[i].data()};
            scale_pointers[i] = &scales[i];
        }
        mNativeChords = std::move(chords); mNativeChordPointers = std::move(chord_pointers);
        mNativeScaleUp = std::move(up); mNativeScaleDown = std::move(down);
        mNativeScales = std::move(scales); mNativeScalePointers = std::move(scale_pointers);
        mChordCount = chord_count; mScaleCount = scale_count;
        mChordPtr = mNativeChordPointers.data(); mScalePtr = mNativeScalePointers.data();
        return true;
    } catch (const galaxy::assets::AssetError&) { return false; }
}
void AudMePlayingParamsHolder::setResource(void* data) {
    const auto bytes = resource(data);
    const auto count = bytes.be32(0), params_at = bytes.be32(4), names_at = bytes.be32(8);
    bytes.check(params_at, std::size_t(count) * 8);
    bytes.check(names_at, std::size_t(count) * 4);
    std::vector<AudMePlayingParams> params(count);
    std::vector<std::string> names(count);
    std::vector<const char*> pointers(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto at = params_at + i * 8;
        params[i] = {bytes.u8(at), bytes.u8(at+1), bytes.u8(at+2), bytes.u8(at+3),
                     bytes.be16(at+4), bytes.u8(at+6), bytes.u8(at+7)};
        const auto offset = bytes.be32(names_at + i * 4);
        bytes.check(offset, 1);
        names[i] = bytes.cstring(offset, bytes.size() - offset);
        pointers[i] = names[i].c_str();
    }
    mNativeParams = std::move(params); mNativeNameStorage = std::move(names); mNativeNames = std::move(pointers);
    mNumEntries = count; mParams = mNativeParams.data(); mNames = mNativeNames.data();
}
void AudMeMgr::setMeSeq(void* data) {
    if (!data) { mMeSeq = nullptr; mNativeSequenceOffsets.clear(); return; }
    const auto bytes = resource(data);
    const auto count = bytes.be32(0);
    bytes.check(4, std::size_t(count) * 4);
    std::vector<s32> positions(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto value = bytes.be32(4 + i * 4);
        if (value != UINT32_MAX && (value > INT32_MAX || value >= bytes.size()))
            throw galaxy::assets::AssetError("music-effect sequence offset outside resource");
        positions[i] = value == UINT32_MAX ? -1 : static_cast<s32>(value);
    }
    mNativeSequenceOffsets = std::move(positions);
    mMeSeq = static_cast<AudMeTable*>(data);
}
s32 AudMeMgr::getSeqStartPos(u32 id) {
    return mMeSeq && id < mNativeSequenceOffsets.size() ? mNativeSequenceOffsets[id] : -1;
}
