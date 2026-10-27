#include "platform/native_input.hpp"
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <revolution/kpad.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <new>
#include <stdexcept>
#include <thread>

namespace {
struct Channel {
    WPADFSStatus raw{};
    WPADSamplingCallback sampling = nullptr;
    WPADConnectCallback connect = nullptr;
    WPADExtensionCallback extension = nullptr;
    WPADInfo* pending_info = nullptr;
    WPADCallback info_callback = nullptr;
    u32 format = WPAD_FMT_CORE_ACC;
    bool dpd = false, blocked = false;
    Channel() { raw.dev = WPAD_DEV_NOT_FOUND; raw.err = WPAD_ERR_NO_CONTROLLER; }
};
struct State {
    std::array<Channel, WPAD_MAX_CONTROLLERS> channels;
    std::uint64_t next_sample, last_poll;
    bool pumping = false;
    explicit State(std::uint64_t now) : next_sample(now), last_poll(now) {}
};
struct Owner {
    galaxy::platform::InputBackend& backend;
    std::thread::id thread = std::this_thread::get_id();
    WPADAlloc allocate = nullptr;
    WPADFree release = nullptr;
    State* state = nullptr;
    explicit Owner(galaxy::platform::InputBackend& value) : backend(value) {}
};
Owner* active = nullptr;
Owner& owner() {
    if (!active || active->thread != std::this_thread::get_id())
        throw std::logic_error("native input is unbound or used from another thread");
    return *active;
}
Channel& channel(s32 index) {
    auto& value = owner();
    if (!value.state || index < 0 || index >= WPAD_MAX_CONTROLLERS)
        throw std::invalid_argument("invalid native controller channel or lifetime");
    return value.state->channels[index];
}
bool connected(const Channel& value) { return value.raw.err == WPAD_ERR_NONE; }
void sample(Owner& value, unsigned index, std::uint64_t when) {
    auto& c = value.state->channels[index];
    auto next = value.backend.sample(index, when);
    if (next.err != WPAD_ERR_NO_CONTROLLER &&
        (next.err != WPAD_ERR_NONE || (next.dev != WPAD_DEV_CORE && next.dev != WPAD_DEV_FREESTYLE)))
        throw std::invalid_argument("native input backend must supply core/Nunchuk or disconnected samples");
    if (next.err == WPAD_ERR_NO_CONTROLLER) c.blocked = false;
    if (c.blocked || next.err == WPAD_ERR_NO_CONTROLLER) {
        next = {}; next.dev = WPAD_DEV_NOT_FOUND; next.err = WPAD_ERR_NO_CONTROLLER;
    }
    const bool was_connected = connected(c);
    const auto previous_type = c.raw.dev;
    c.raw = next;
    if (was_connected != connected(c) && c.connect)
        c.connect(index, connected(c) ? WPAD_ERR_NONE : WPAD_ERR_NO_CONTROLLER);
    if (connected(c) && (!was_connected || previous_type != c.raw.dev) && c.extension)
        c.extension(index, c.raw.dev);
    if (c.pending_info) {
        const auto callback = c.info_callback;
        *c.pending_info = {};
        if (connected(c)) {
            c.pending_info->dpd = c.dpd; c.pending_info->attach = c.raw.dev == WPAD_DEV_FREESTYLE;
            c.pending_info->battery = std::min<u8>(value.backend.battery(index), WPAD_BATTERY_LEVEL_MAX);
            c.pending_info->lowBat = c.pending_info->battery <= WPAD_BATTERY_LEVEL_LOW;
        }
        c.pending_info = nullptr; c.info_callback = nullptr;
        if (callback) callback(index, connected(c) ? WPAD_ERR_NONE : WPAD_ERR_NO_CONTROLLER);
    }
    if (c.sampling) c.sampling(index);
}
}
namespace galaxy::platform {
struct NativeInputBinding::Impl : Owner { explicit Impl(InputBackend& backend) : Owner(backend) {} };
std::uint64_t InputBackend::monotonic_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
NativeInputBinding::NativeInputBinding(InputBackend& backend) : impl_(std::make_unique<Impl>(backend)) {
    if (active) throw std::logic_error("native input already bound");
    active = impl_.get();
}
NativeInputBinding::~NativeInputBinding() {
    if (active != impl_.get() || active->thread != std::this_thread::get_id()) std::abort();
    stop_native_input(); active = nullptr;
}
void stop_native_input() noexcept {
    if (!active) return;
    if (active->thread != std::this_thread::get_id() || (active->state && active->state->pumping)) std::abort();
    if (!active->state) return;
    for (unsigned i = 0; i < WPAD_MAX_CONTROLLERS; ++i) active->backend.rumble(i, false);
    active->state->~State(); active->release(active->state); active->state = nullptr;
    active->allocate = nullptr; active->release = nullptr;
}
void pump_native_input() {
    auto& value = owner();
    if (!value.state) throw std::logic_error("native controller service not initialized");
    auto& state = *value.state;
    if (state.pumping) throw std::logic_error("recursive native input pump");
    const auto now = value.backend.monotonic_ns();
    constexpr std::uint64_t interval = 5000000, history = 120;
    if (now < state.last_poll || now > UINT64_MAX - interval)
        throw std::runtime_error("invalid native input clock");
    state.last_poll = now;
    if (now >= state.next_sample && (now - state.next_sample) / interval >= history)
        state.next_sample = now - (history - 1) * interval;
    state.pumping = true;
    try {
        while (state.next_sample <= now) {
            for (unsigned i = 0; i < WPAD_MAX_CONTROLLERS; ++i) sample(value, i, state.next_sample);
            state.next_sample += interval;
        }
    } catch (...) { state.pumping = false; throw; }
    state.pumping = false;
}
}
extern "C" {
u32 WPADGetWorkMemorySize() {
    return sizeof(State) + alignof(State) + sizeof(JKRExpHeap) + sizeof(JKRExpHeap::CMemBlock);
}
void WPADRegisterAllocator(WPADAlloc allocate, WPADFree release) {
    auto& value = owner();
    if (value.state || !allocate || !release) throw std::logic_error("invalid active input allocator replacement");
    value.allocate = allocate; value.release = release;
}
void WPADInit() {
    auto& value = owner();
    if (value.state || !value.allocate || !value.release) throw std::logic_error("native input requires an inactive registered allocator");
    auto* storage = value.allocate(sizeof(State));
    if (!storage) throw std::bad_alloc();
    if (reinterpret_cast<std::uintptr_t>(storage) % alignof(State)) { value.release(storage); throw std::runtime_error("unaligned native input storage"); }
    try { value.state = new (storage) State(value.backend.monotonic_ns()); }
    catch (...) { value.release(storage); throw; }
}
s32 WPADGetStatus() { return active && owner().state ? WPAD_STATE_SETUP : WPAD_STATE_DISABLED; }
s32 WPADProbe(s32 index, u32* type) { auto& c = channel(index); if (type) *type = c.raw.dev; return c.raw.err; }
void WPADDisconnect(s32 index) { auto& c = channel(index); c.blocked = true; }
WPADConnectCallback WPADSetConnectCallback(s32 index, WPADConnectCallback callback) {
    auto& c = channel(index); const auto old = c.connect; c.connect = callback; return old;
}
WPADExtensionCallback WPADSetExtensionCallback(s32 index, WPADExtensionCallback callback) {
    auto& c = channel(index); const auto old = c.extension; c.extension = callback; return old;
}
WPADSamplingCallback WPADSetSamplingCallback(s32 index, WPADSamplingCallback callback) {
    auto& c = channel(index); const auto old = c.sampling; c.sampling = callback; return old;
}
u32 WPADGetDataFormat(s32 index) { return channel(index).format; }
s32 WPADSetDataFormat(s32 index, u32 format) {
    auto& c = channel(index);
    if (format > WPAD_FMT_FREESTYLE_ACC_DPD) return WPAD_ERR_INVALID;
    c.format = format; return WPAD_ERR_NONE;
}
void WPADRead(s32 index, void* output) {
    if (!output) throw std::invalid_argument("null raw input destination");
    auto& c = channel(index);
    const auto bytes = c.format <= WPAD_FMT_CORE_ACC_DPD ? sizeof(WPADStatus) : sizeof(WPADFSStatus);
    auto raw = c.raw;
    if (!c.dpd) for (auto& object : raw.obj) object.size = 0;
    std::memcpy(output, &raw, bytes);
}
void WPADGetAccGravityUnit(s32 index, u32 type, WPADAcc* output) {
    channel(index);
    if (!output || (type != WPAD_DEV_CORE && type != WPAD_DEV_FREESTYLE)) throw std::invalid_argument("invalid virtual controller calibration");
    *output = WPADAcc{100,100,100};
}
u8 WPADGetSensorBarPosition() { return WPAD_SENSOR_BAR_POS_TOP; }
u8 WPADGetDpdSensitivity() { return 2; }
BOOL WPADIsDpdEnabled(s32 index) { return channel(index).dpd; }
s32 WPADControlDpd(s32 index, u32 command, WPADCallback callback) {
    auto& c = channel(index);
    if (!connected(c)) return WPAD_ERR_NO_CONTROLLER;
    if (command > 3) return WPAD_ERR_INVALID;
    c.dpd = command != 0;
    if (callback) callback(index, WPAD_ERR_NONE);
    return WPAD_ERR_NONE;
}
s32 WPADGetInfoAsync(s32 index, WPADInfo* output, WPADCallback callback) {
    auto& c = channel(index);
    if (!output) return WPAD_ERR_INVALID;
    if (c.pending_info) return WPAD_ERR_BUSY;
    c.pending_info = output; c.info_callback = callback; return WPAD_ERR_NONE;
}
void WPADControlMotor(s32 index, u32 command) {
    auto& c = channel(index);
    if (command > WPAD_MOTOR_RUMBLE) throw std::invalid_argument("invalid virtual rumble command");
    owner().backend.rumble(index, connected(c) && command == WPAD_MOTOR_RUMBLE);
}
void WPADSetAutoSleepTime(u8) { owner(); }
BOOL WPADIsSpeakerEnabled(s32 index) { channel(index); return FALSE; }
u8 WPADGetSpeakerVolume() { return 0; }
s32 WPADControlSpeaker(s32 index, u32, WPADCallback) { return connected(channel(index)) ? WPAD_ERR_NOPERM : WPAD_ERR_NO_CONTROLLER; }
BOOL WPADCanSendStreamData(s32 index) { channel(index); return FALSE; }
s32 WPADSendStreamData(s32 index, void*, u16) { return connected(channel(index)) ? WPAD_ERR_NOPERM : WPAD_ERR_NO_CONTROLLER; }
s32 PetariKPADRead(s32, KPADStatus[], u32);
s32 KPADRead(s32 index, KPADStatus output[], u32 capacity) {
    channel(index);
    if (!output || !capacity) return 0;
    galaxy::platform::pump_native_input();
    return PetariKPADRead(index, output, std::min<u32>(capacity, 120));
}
}
