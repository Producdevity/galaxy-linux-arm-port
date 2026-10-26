#include <JSystem/JAudio2/JAUAudioArcInterpreter.hpp>
#include "assets/byte_view.hpp"
#include "compat/native_archive.hpp"

bool JAUAudioArcInterpreter::parse(const void* data, std::size_t size) {
    mBase = static_cast<const u8*>(data);
    mReadPtr = mBase;
    mNativeSize = size;
    mNativeEnded = false;
    if (!data || size < 8 || size > galaxy::compat::native_archive_byte_limit) return false;
    try {
        if (readU32_() != 0x41415f3c) return false;
        while (readCommand_()) {}
        return mNativeEnded;
    } catch (const galaxy::assets::AssetError&) {
        return false;
    }
}
u8 JAUAudioArcInterpreter::readU8_() {
    const auto value = galaxy::assets::ByteView(mBase, mNativeSize).u8(mReadPtr - mBase);
    ++mReadPtr;
    return value;
}
u32 JAUAudioArcInterpreter::readU32_() {
    const auto value = galaxy::assets::ByteView(mBase, mNativeSize).be32(mReadPtr - mBase);
    mReadPtr += 4;
    return value;
}
const void* JAUAudioArcInterpreter::getContent_(u32 offset, u32 length) const {
    return galaxy::assets::ByteView(mBase, mNativeSize).subview(offset, length).data();
}
