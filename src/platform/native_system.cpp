#include "platform/cpu_write_report.hpp"
#include "platform/native_system.hpp"
#include <revolution/sc.h>
#include <revolution/os/OSCache.h>
#include <revolution/base/PPCArch.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>

namespace {
std::atomic<bool> widescreen{false};
std::atomic<int> star_bit_reach{1};
std::mutex settings_mutex;
std::string settings_path;
void cpu_memory_barrier(void* address, u32 bytes) {
    if ((!address && bytes) || bytes > UINTPTR_MAX - reinterpret_cast<std::uintptr_t>(address))
        throw std::invalid_argument("invalid native CPU cache span");
    std::atomic_thread_fence(std::memory_order_seq_cst);
}
void cpu_wrote(void* address, u32 bytes) {
    cpu_memory_barrier(address, bytes);
    if (const auto report = galaxy::platform::cpu_write_report.load(std::memory_order_acquire)) report(address, bytes);
}
}
void galaxy::platform::set_widescreen(bool value) { widescreen.store(value, std::memory_order_relaxed); }
void galaxy::platform::load_settings(const char* directory) {
    std::lock_guard<std::mutex> lock(settings_mutex);
    settings_path = directory ? std::string(directory) + "/settings.txt" : std::string();
    std::ifstream input(settings_path);
    for (std::string line; std::getline(input, line);) {
        int level = 0;
        if (std::sscanf(line.c_str(), "star_bit_reach=%d", &level) == 1 && level >= 1 && level <= star_bit_reach_levels)
            ::star_bit_reach.store(level, std::memory_order_relaxed);
    }
}
int galaxy::platform::star_bit_reach() { return ::star_bit_reach.load(std::memory_order_relaxed); }
void galaxy::platform::set_star_bit_reach(int level) {
    level = std::clamp(level, 1, star_bit_reach_levels);
    if (::star_bit_reach.exchange(level, std::memory_order_relaxed) == level) return;
    std::lock_guard<std::mutex> lock(settings_mutex);
    if (settings_path.empty()) return;
    const auto temporary = settings_path + ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        output << "star_bit_reach=" << level << '\n';
        if (!output.flush()) {
            std::fprintf(stderr, "Settings: could not write %s\n", temporary.c_str());
            return;
        }
    }
    if (std::rename(temporary.c_str(), settings_path.c_str()) != 0)
        std::fprintf(stderr, "Settings: could not replace %s\n", settings_path.c_str());
}
extern "C" {
u8 SCGetLanguage() { return SC_LANG_ENGLISH; }
u8 SCGetSoundMode() { return SC_SOUND_MODE_STEREO; }
u8 SCGetAspectRatio() { return widescreen.load(std::memory_order_relaxed) ? SC_ASPECT_RATIO_16x9 : SC_ASPECT_RATIO_4x3; }
u8 SCGetProgressiveMode() { return SC_PROGRESSIVE_MODE_ON; }
u8 SCGetEuRgb60Mode() { return SC_EURGB60_MODE_OFF; }
void DCFlushRange(void* address, u32 bytes) { cpu_wrote(address, bytes); }
void DCStoreRange(void* address, u32 bytes) { cpu_wrote(address, bytes); }
void DCStoreRangeNoSync(void* address, u32 bytes) { cpu_wrote(address, bytes); }
void DCInvalidateRange(void* address, u32 bytes) { cpu_wrote(address, bytes); }
void PPCSync() { std::atomic_thread_fence(std::memory_order_seq_cst); }
}
