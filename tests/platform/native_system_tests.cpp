#include <revolution/sc.h>
#include <revolution/os/OSCache.h>
#include <revolution/base/PPCArch.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
namespace { void require(bool value) { if (!value) std::abort(); } }
int main() {
    require(SCGetLanguage()==SC_LANG_ENGLISH && SCGetAspectRatio()==SC_ASPECT_RATIO_4x3 &&
        SCGetSoundMode()==SC_SOUND_MODE_STEREO && SCGetProgressiveMode()==SC_PROGRESSIVE_MODE_ON &&
        SCGetEuRgb60Mode()==SC_EURGB60_MODE_OFF);
    std::array<unsigned char,97> bytes{}; bytes[0]=19;bytes[96]=37;const auto expected=bytes;
    for (auto function : {DCFlushRange,DCStoreRange,DCStoreRangeNoSync,DCInvalidateRange}) {
        function(bytes.data()+1,95);function(nullptr,0);require(bytes==expected);
        bool rejected=false;try{function(nullptr,1);}catch(const std::invalid_argument&){rejected=true;}require(rejected);
        rejected=false;try{function(reinterpret_cast<void*>(UINTPTR_MAX-3),8);}catch(const std::invalid_argument&){rejected=true;}require(rejected);
    }
    PPCSync();std::puts("native 4:3 system settings and coherent CPU cache spans passed");
}
