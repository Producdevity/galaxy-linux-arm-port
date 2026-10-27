#include "platform/native_dsp.hpp"
#include "platform/native_aralt.hpp"
#include <JSystem/JAudio2/JASDSPInterface.hpp>
#include <JSystem/JAudio2/JASCriticalSection.hpp>
#include <algorithm>
#include <array>
#include <JSystem/JAudio2/dspproc.hpp>
#include <JSystem/JKernel/JKRHeap.hpp>
#include <revolution/aralt.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <thread>

namespace {
struct EffectSpan { const s16* data=nullptr; std::size_t bytes=0; };
struct State {
    bool booted=false, tables=false, failed=false, frame=false, mail=false;
    std::thread::id owner;
    void (*callback)(void*)=nullptr;
    JASDsp::TChannel* channels=nullptr;
    JASDsp::FxBuf* effects=nullptr;
    std::array<EffectSpan,4> effect_spans{};
    const void* resample=nullptr;
    const void* adpcm=nullptr;
    void* aram=nullptr;
    unsigned voices=0, subframes=0, completed=0, group=0;
    s16* left=nullptr; s16* right=nullptr;
    std::uint64_t total=0;
} state;
std::atomic<u16> mixer_level{0x4000};
[[noreturn]] void fail(const char* reason) { state.failed=true; throw std::runtime_error(reason); }
void owner() {
    if (!state.booted || state.owner!=std::this_thread::get_id() || state.failed)
        fail("native DSP is unbooted, failed, or used from another thread");
}
bool aligned(std::uintptr_t value) { return value && !(value&31); }
}
namespace galaxy::platform {
void dsp_memory_fence(const void* data,std::size_t bytes) {
    if ((!data&&bytes) || bytes>UINTPTR_MAX-reinterpret_cast<std::uintptr_t>(data))
        fail("invalid native DSP memory span");
    std::atomic_thread_fence(std::memory_order_seq_cst);
}
void register_dsp_effect_buffer(unsigned index, std::int16_t* data, std::size_t bytes) {
    JASCriticalSection guard;
    if (!state.booted || index >= state.effect_spans.size() || (!data != !bytes) ||
        (reinterpret_cast<std::uintptr_t>(data) & 1) || bytes > 0x2800 * sizeof(s16) || (bytes & 1) ||
        bytes > UINTPTR_MAX - reinterpret_cast<std::uintptr_t>(data))
        throw std::invalid_argument("invalid native DSP effect-history span");
    state.effect_spans[index] = {data,bytes};
}
void shutdown_native_dsp() noexcept {
    state=State{}; mixer_level.store(0x4000);
    JASDsp::CH_BUF=nullptr; JASDsp::FX_BUF=nullptr;
}
DspStartupStats native_dsp_stats() { return {state.booted,state.tables,state.total}; }
}
void DspBoot(void (*callback)(void*)) {
    if (state.booted) { owner(); if(state.callback!=callback)fail("DSP callback changed while active"); return; }
    if (!callback) fail("native DSP requires a completion callback");
    state=State{}; state.booted=true;state.owner=std::this_thread::get_id();state.callback=callback;
}
void JASDsp::boot(void (*callback)(void*)) {
    DspBoot(callback);
    ::DsetVARAM(JKRHeap::getAltAramStartAdr());
}
void JASDsp::finishWork(u16) { fail("native DSP work-token commands are not implemented"); }
void DsetVARAM(void* base) {
    owner();
    const auto* backing=galaxy::platform::audio_aram_span(ARGetBaseAddress(),0)-ARGetBaseAddress();
    if(base!=backing)fail("DSP ARAM base does not match registered backing");
    state.aram=base;
}
void DsetupTable(u32 count,std::uintptr_t channels,std::uintptr_t resample,std::uintptr_t adpcm,std::uintptr_t effects) {
    owner();
    if(state.frame || !state.aram || !count || count>64 || !aligned(channels) || !aligned(resample) || !aligned(adpcm) || !aligned(effects))
        fail("invalid native DSP setup tables");
    state.voices=count;state.channels=reinterpret_cast<JASDsp::TChannel*>(channels);
    state.effects=reinterpret_cast<JASDsp::FxBuf*>(effects);
    state.resample=reinterpret_cast<const void*>(resample);state.adpcm=reinterpret_cast<const void*>(adpcm);state.tables=true;
}
void DsetMixerLevel(f32 value) {
    if(!std::isfinite(value) || value<0 || value>65535.0f/4096.0f)fail("unsupported DSP mixer level");
    mixer_level.store(static_cast<u16>(value*4096.0f));
}
void DsyncFrame2(u32 subframes,std::uintptr_t left,std::uintptr_t right) {
    owner();const auto bytes=std::size_t(subframes)*80*sizeof(s16);
    if(!state.tables || state.frame || state.mail || !subframes || subframes>10 || !left || !right || (left&1) || (right&1) ||
       bytes>UINTPTR_MAX-left || bytes>UINTPTR_MAX-right || (left<right+bytes && right<left+bytes))
        fail("invalid native DSP stereo frame");
    state.subframes=subframes;state.completed=0;state.group=0;state.left=reinterpret_cast<s16*>(left);state.right=reinterpret_cast<s16*>(right);state.frame=true;
}
void DsyncFrame2ch(u32 n,std::uintptr_t left,std::uintptr_t right) { DsyncFrame2(n,left,right); }
void DsyncFrame4ch(u32,std::uintptr_t,std::uintptr_t,std::uintptr_t,std::uintptr_t) { fail("native DSP four-channel frames are not implemented"); }
void DSPReleaseHalt2(u32 group) {
    JASCriticalSection guard;
    owner();
    if(!state.frame || state.mail || group!=state.group)fail("out-of-order DSP voice-group release");
    if(group!=3){++state.group;return;}
    // Zero input and zero delay/filter histories remain zero under linear effects.
    for(unsigned i=0;i<state.voices;++i)if(state.channels[i].mIsActive)fail("native DSP active-voice rendering is not implemented");
    for (unsigned i=0;i<4;++i) {
        const auto& effect=state.effects[i];
        if (!effect._0) continue;
        const auto& span=state.effect_spans[i];
        const auto samples=std::size_t(effect._2)*80;
        if (effect._0!=1 || !samples || !span.data || effect._4!=span.data || samples>span.bytes/sizeof(s16))
            fail("unsupported native DSP effect configuration or history span");
        if (std::any_of(span.data,span.data+samples,[](s16 value){return value!=0;}))
            fail("native DSP nonzero effect-history rendering is not implemented");
    }
    std::memset(state.left+state.completed*80,0,80*sizeof(s16));
    std::memset(state.right+state.completed*80,0,80*sizeof(s16));
    ++state.completed;++state.total;state.group=0;if(state.completed==state.subframes)state.frame=false;
    state.mail=true;state.callback(nullptr);
    if(state.mail)fail("DSP callback did not consume its completion mail");
}
extern "C" u32 DSPCheckMailFromDSP() { owner();return state.mail?1:0; }
extern "C" u32 DSPReadMailFromDSP() { owner();if(!state.mail)fail("empty DSP mailbox read");state.mail=false;return 0xF355FF00; }
