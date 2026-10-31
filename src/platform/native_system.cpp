#include "platform/cpu_write_report.hpp"
#include "platform/native_system.hpp"
#include <revolution/sc.h>
#include <revolution/os/OSCache.h>
#include <revolution/base/PPCArch.h>
#include <atomic>
#include <cstdint>
#include <stdexcept>

namespace {
std::atomic<bool> widescreen{false};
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
