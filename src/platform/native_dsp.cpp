#include "platform/native_dsp.hpp"
#include "platform/native_aralt.hpp"
#include "platform/jas_wave_decoder.hpp"
#include <JSystem/JAudio2/JASWaveInfo.hpp>
#include <optional>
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
#include <utility>

namespace {
struct EffectSpan { s16* data=nullptr; std::size_t bytes=0; };
struct Voice {
    std::optional<galaxy::platform::JasWaveCursor> cursor;
    galaxy::platform::JasWavePlayback playback;
    std::uint32_t aram_offset = 0, control_end = 0;
    bool streaming = false;
    s32 remaining = 0, read_offset = 0;
    u16 cached = 0;
    unsigned fraction = 0, tail = 0;
    std::array<s16,4> resample_history{};
    // x[n-1], y[n-1]
    std::array<s16,2> distortion{};
    // The FIR's previous seven inputs, oldest first.
    std::array<s16,7> fir{};
    // x[n-1], x[n-2], y[n-1], y[n-2]
    std::array<s16,4> biquad{};
    bool converted = false, exhausted = false;
    // Oscillator source type, or -1 for a wave, and its 16-bit phase.
    int oscillator = -1;
    u16 phase = 0;
};
struct State {
    bool booted=false, tables=false, failed=false, frame=false, mail=false;
    std::thread::id owner;
    void (*callback)(void*)=nullptr;
    JASDsp::TChannel* channels=nullptr;
    JASDsp::FxBuf* effects=nullptr;
    std::array<EffectSpan,4> effect_spans{};
    // Each effect line's next history block and the last eight samples it read.
    std::array<unsigned,4> effect_block{};
    std::array<std::array<s16,8>,4> effect_tail{};
    const void* resample=nullptr;
    const void* adpcm=nullptr;
    void* aram=nullptr;
    unsigned voices=0, subframes=0, completed=0, group=0;
    s16* left=nullptr; s16* right=nullptr;
    std::uint64_t total=0;
} state;
std::array<Voice,64> voice_state;
std::atomic<u16> mixer_level{0x4000};
[[noreturn]] void fail(const char* reason) { state.failed=true; throw std::runtime_error(reason); }
void owner() {
    if (!state.booted || state.owner!=std::this_thread::get_id() || state.failed)
        fail("native DSP is unbooted, failed, or used from another thread");
}
bool aligned(std::uintptr_t value) { return value && !(value&31); }
unsigned voice_index(const JASDsp::TChannel* channel) {
    owner();
    const auto base = reinterpret_cast<std::uintptr_t>(state.channels);
    const auto address = reinterpret_cast<std::uintptr_t>(channel);
    if (!state.tables || address < base || (address - base) % sizeof(*channel) ||
        (address - base) / sizeof(*channel) >= state.voices)
        fail("native DSP voice does not belong to the registered table");
    return (address - base) / sizeof(*channel);
}
int signed16(unsigned value) { return static_cast<std::int16_t>(value); }
// Mixing buses: main left/right, then the inputs of effect lines 0-3.
int bus_slot(unsigned address) {
    switch (address) {
    case 0x0d00: return 0;
    case 0x0d60: return 1;
    case 0x0dc0: return 2;
    case 0x0e20: return 3;
    case 0x0e80: return 4;
    case 0x0ee0: return 5;
    default: return -1;
    }
}
// Floor division by 2^shift: an arithmetic right shift.
std::int64_t floor_shift(std::int64_t value, unsigned shift) { return value >> shift; }
bool cursor_changed(const JASDsp::TChannel& channel, const Voice& voice) {
    return !channel._8 && (channel._74 != voice.remaining || channel._70 != voice.read_offset ||
        channel._64 != voice.cached || channel._114 != s32(voice.control_end) ||
        ((voice.streaming || voice.playback.loop) && channel._110 != voice.playback.loop_start) ||
        bool(channel._102) != voice.playback.loop);
}
void apply_stream_window(Voice& voice, const JASDsp::TChannel& channel) {
    if (!voice.streaming || channel._74 < 0 || channel._114 < 0 ||
        channel._70 != voice.read_offset || channel._64 != voice.cached)
        fail("native DSP invalid stream progress edit");
    try {
        voice.cursor->set_pcm_window(channel._102 != 0, channel._110, channel._114,
                                     u32(channel._74) + channel._64);
    } catch (const galaxy::assets::AssetError&) {
        fail("native DSP stream window exceeds its allocation");
    }
    voice.playback.loop = channel._102 != 0;
    voice.playback.loop_start = channel._110;
    voice.playback.loop_end = voice.control_end = channel._114;
}
void validate_voice(unsigned index) {
    const auto& channel = state.channels[index];
    if (!channel.mIsActive || channel.mIsFinished) return;
    const auto& voice = voice_state[index];
    if (!voice.cursor && voice.oscillator < 0) fail("native DSP active voice has no prepared sample source");
    if (channel.mPitch > 0x7fff || channel.mForcedStop > 1)
        fail("native DSP invalid stop flag or invalid pitch");
    // Bit 5 enables the biquad and the low five bits give the FIR length. JAudio only
    // ever selects its eight-coefficient table.
    if ((channel.mFilterMode & 0x1f) > 8)
        fail("native DSP FIR longer than eight taps is unsupported");
    // Automatic mixing: _50 is the left/right position over the front/back one, _52 the
    // reverb send. Only front positions are mixed; the rear buses are not implemented.
    if (channel._58 && ((channel._50 >> 8) > 127 || (channel._50 & 255) || channel._52 > 32767 || channel._54 > 32767 || channel._56 > 32767))
        fail("native DSP automatic surround routing or gain is unsupported");
    if (voice.cursor && cursor_changed(channel,voice)) {
        auto validated = voice;
        apply_stream_window(validated,channel);
    }
    if (!channel._58) for (const auto& bus : channel._10) {
        if (bus[3]) fail("native DSP mixer control flags are unsupported");
        if ((bus[1] || bus[2]) && bus[0] && bus_slot(bus[0]) < 0)
            fail("native DSP rear or unknown bus routing is not implemented");
    }
}
unsigned pan_gain(unsigned pan) {
    const auto* table = static_cast<const u32*>(state.resample);
    const unsigned position = pan * 128, index = position / 127, fraction = position % 127;
    const auto quarter = [&](unsigned i) -> unsigned {
        if (i >= 128) return 32768;
        const auto word = table[256 + i / 2];
        return (word >> (i % 2 ? 0 : 16)) & 65535;
    };
    return (quarter(index) * (127 - fraction) + quarter(index + 1) * fraction + 63) / 127;
}
s16 next_voice_sample(Voice& voice, u16 pitch) {
    if (!voice.converted && pitch == 4096) {
        s16 sample = 0;
        if (voice.cursor->read(sample)) voice.tail = 4;
        else if (voice.tail) --voice.tail;
        for (unsigned j = 0; j < 3; ++j) voice.resample_history[j] = voice.resample_history[j + 1];
        voice.resample_history[3] = sample;
        return sample;
    }
    voice.converted = true;
    voice.fraction += pitch;
    const unsigned steps = voice.fraction >> 12;
    voice.fraction &= 4095;
    for (unsigned i = 0; i < steps; ++i) {
        s16 sample = 0;
        if (voice.cursor->read(sample)) voice.tail = 4;
        else if (voice.tail) --voice.tail;
        if (!voice.tail && voice.cursor->finished()) voice.exhausted = true;
        for (unsigned j = 0; j < 3; ++j) voice.resample_history[j] = voice.resample_history[j + 1];
        voice.resample_history[3] = sample;
    }
    // Each phase holds its four taps as two words, the first tap of each pair in the high half.
    const auto* taps = static_cast<const u32*>(state.resample) + (voice.fraction >> 6) * 2;
    const auto& h = voice.resample_history;
    const std::int64_t sum = std::int64_t(h[0]) * signed16(taps[0] >> 16) + std::int64_t(h[1]) * signed16(taps[0]) +
                             std::int64_t(h[2]) * signed16(taps[1] >> 16) + std::int64_t(h[3]) * signed16(taps[1]);
    return std::clamp<std::int64_t>(floor_shift(sum,15),-32768,32767);
}
// Oscillators run at the output rate with the pitch as phase step: type 0 is a square
// wave and type 3 one with a quarter duty cycle, both at +-0x4000; type 1 is a full-scale
// saw. The phase keeps 16 bits between subframes.
void oscillate(Voice& voice, u16 pitch, std::array<s16,80>& samples) {
    if (voice.oscillator == 1) {
        for (auto& sample : samples) { sample = s16(voice.phase); voice.phase = u16(voice.phase + (pitch >> 1)); }
        return;
    }
    const unsigned shift = voice.oscillator == 0 ? 1 : 2, mask = (1u << shift) - 1;
    std::uint32_t position = std::uint32_t(voice.phase) << shift;
    for (auto& sample : samples) {
        sample = (position >> 16) & mask ? s16(-0x4000) : s16(0x4000);
        position += std::uint32_t(pitch) << (shift - 1);
    }
    voice.phase = u16(position >> shift);
}
// y[n] = y[n-1] + ((x[n] - x[n-1]) * c >> 7), saturating: gain c/128 on every step, so
// large amounts clip the waveform. IIR slot 4 holds c; zero bypasses the stage.
s16 distort(Voice& voice, u16 c, s16 x) {
    auto& h = voice.distortion;
    const auto y = static_cast<s16>(std::clamp<std::int64_t>(h[1] + floor_shift(std::int64_t(x - h[0]) * c, 7), -32768, 32767));
    h = {x, y};
    return y;
}
// N taps over the newest N inputs with c[0] on the oldest, the order of the effect-line
// filter. Reversing the taps would only change the phase response.
s16 fir(Voice& voice, const s16* c, unsigned taps, s16 x) {
    auto& h = voice.fir;
    std::int64_t sum = std::int64_t(c[taps - 1]) * x;
    for (unsigned k = 0; k + 1 < taps; ++k) sum += std::int64_t(c[k]) * h[8 - taps + k];
    std::copy(h.begin() + 1, h.end(), h.begin());
    h.back() = x;
    return std::clamp<std::int64_t>(floor_shift(sum, 15), -32768, 32767);
}
// y[n] = (c0 x[n-1] + c1 x[n-2] + c2 y[n-1] + c3 y[n-2]) >> 15. The identity set
// {0x7fff, 0, 0, 0} passes samples through without the one-sample delay.
s16 biquad(Voice& voice, const s16* c, s16 x) {
    if (c[0] == 0x7fff && !c[1] && !c[2] && !c[3]) return x;
    auto& h = voice.biquad;
    std::int64_t sum = 0;
    for (unsigned i = 0; i < 4; ++i) sum += std::int64_t(c[i]) * h[i];
    const auto y = static_cast<s16>(std::clamp<std::int64_t>(floor_shift(sum, 15), -32768, 32767));
    h = {x, h[0], y, h[2]};
    return y;
}
void validate_effect(unsigned index) {
    const auto& effect = state.effects[index];
    if (!effect._0) return;
    const auto& span = state.effect_spans[index];
    const auto samples = std::size_t(effect._2) * 80;
    if (effect._0 > 3 || !samples || !span.data || effect._4 != span.data || samples > span.bytes / sizeof(s16))
        fail("unsupported native DSP effect configuration or history span");
    for (const unsigned destination : {unsigned(effect._8), unsigned(effect._C)})
        if (destination && destination != 0x0d00 && destination != 0x0d60)
            fail("native DSP effect output to an auxiliary or rear bus is not implemented");
}
// Effect lines are delays of `_2` subframes. Each subframe a line reads the block it
// wrote that long ago, runs the 8-tap filter over it (bit 0: before its output, bit 1:
// after), adds it to its two destinations and seeds its own input bus with the result.
// Voice sends then add to that bus, and the bus is written back as the newest block.
using Mix = std::array<std::int64_t,80>;
void effect_returns(std::array<Mix,6>& mixed) {
    for (unsigned index = 0; index < 4; ++index) {
        const auto& effect = state.effects[index];
        if (!effect._0) continue;
        auto& tail = state.effect_tail[index];
        const auto* block = state.effect_spans[index].data + (state.effect_block[index] % effect._2) * 80;
        std::array<s16,88> buffer;
        std::copy(tail.begin(), tail.end(), buffer.begin());
        std::copy(block, block + 80, buffer.begin() + 8);
        std::copy(buffer.begin() + 80, buffer.end(), tail.begin());
        const auto filter = [&] {
            for (unsigned i = 0; i < 80; ++i) {
                std::int64_t sum = 0;
                for (unsigned tap = 0; tap < 8; ++tap) sum += std::int64_t(buffer[i + tap]) * signed16(effect._10[tap]);
                buffer[i] = std::clamp<std::int64_t>(floor_shift(sum, 15), -32768, 32767);
            }
        };
        if (effect._0 & 1) filter();
        for (const auto& [destination, gain] : {std::pair<unsigned,int>{effect._8, effect._A}, {effect._C, effect._E}}) {
            if (!destination) continue;
            auto& output = mixed[destination == 0x0d00 ? 0 : 1];
            for (unsigned i = 0; i < 80; ++i) output[i] += std::int64_t(buffer[i]) * gain;
        }
        if (effect._0 & 2) filter();
        for (unsigned i = 0; i < 80; ++i) mixed[2 + index][i] = std::int64_t(buffer[i]) << 15;
    }
}
void effect_writes(const std::array<Mix,6>& mixed) {
    for (unsigned index = 0; index < 4; ++index) {
        const auto& effect = state.effects[index];
        if (!effect._0) continue;
        auto& position = state.effect_block[index];
        position %= effect._2;
        auto* block = state.effect_spans[index].data + position * 80;
        for (unsigned i = 0; i < 80; ++i)
            block[i] = std::clamp<std::int64_t>(floor_shift(mixed[2 + index][i], 15), -32768, 32767);
        position = (position + 1) % effect._2;
    }
}
void render_subframe(s16* left, s16* right) {
    std::array<Mix,6> mixed{};
    effect_returns(mixed);
    for (unsigned index = 0; index < state.voices; ++index) {
        auto& channel = state.channels[index];
        if (!channel.mIsActive || channel.mIsFinished) continue;
        auto& voice = voice_state[index];
        if (voice.cursor && cursor_changed(channel,voice)) apply_stream_window(voice,channel);
        const bool stopping = channel.mForcedStop != 0;
        const auto pan = channel._50 >> 8;
        const unsigned left_gain = channel._58 ? pan_gain(127 - pan) : 0;
        const unsigned right_gain = channel._58 ? pan_gain(pan) : 0;
        if (!channel.mPauseFlag) {
            std::array<s16,80> generated;
            if (voice.oscillator >= 0) oscillate(voice, channel.mPitch, generated);
            // The JAS critical section held by the caller keeps the channel fixed for the subframe.
            const u16 pitch = channel.mPitch, distortion = channel.iir_filter_params[4];
            const unsigned taps = channel.mFilterMode & 0x1f;
            const bool filtered = channel.mFilterMode & 0x20, automatic = channel._58;
            const s32 start = channel._54, change = (stopping ? 0 : s32(channel._56)) - start, send = channel._52;
            for (unsigned sample_index = 0; sample_index < 80; ++sample_index) {
                auto sample = voice.oscillator >= 0 ? generated[sample_index] : next_voice_sample(voice,pitch);
                if (distortion) sample = distort(voice, distortion, sample);
                if (taps) sample = fir(voice, channel.fir_filter_params, taps, sample);
                if (filtered) sample = biquad(voice, channel.iir_filter_params, sample);
                if (automatic) {
                    const auto volume = change ? start + change * s32(sample_index + 1) / 80 : start;
                    const auto scaled = std::int64_t(sample) * volume;
                    const auto front_left = floor_shift(scaled * left_gain,15), front_right = floor_shift(scaled * right_gain,15);
                    mixed[0][sample_index] += front_left;
                    mixed[1][sample_index] += front_right;
                    // The front reverb sends feed effect lines 2 and 3.
                    if (send) {
                        mixed[4][sample_index] += floor_shift(front_left * send,15);
                        mixed[5][sample_index] += floor_shift(front_right * send,15);
                    }
                } else for (const auto& bus : channel._10) {
                    if (!bus[0] || (!bus[1] && !bus[2])) continue;
                    const auto output = bus_slot(bus[0]);
                    const auto initial = signed16(bus[2]), change = (stopping ? 0 : signed16(bus[1])) - initial;
                    const auto volume = change ? initial + change * s32(sample_index + 1) / 80 : initial;
                    mixed[output][sample_index] += std::int64_t(sample) * volume;
                }
            }
        }
        if (channel._58) channel._54 = stopping ? 0 : channel._56;
        else for (auto& bus : channel._10) bus[2] = stopping ? 0 : bus[1];
        channel._8 = 0;
        if (voice.oscillator >= 0) {
            channel._60 = voice.phase;
            if (stopping) channel.mIsFinished = 1;
            continue;
        }
        channel._60 = voice.fraction;
        channel._64 = voice.cached = voice.cursor->decoded_remaining();
        channel._74 = voice.remaining = voice.cursor->remaining_samples() - voice.cached;
        channel._70 = voice.read_offset = voice.aram_offset + voice.cursor->encoded_offset();
        channel._110 = voice.playback.loop_start;
        channel._114 = voice.control_end;
        if (stopping || (voice.converted ? voice.exhausted : voice.cursor->finished())) channel.mIsFinished = 1;
    }
    effect_writes(mixed);
    const auto level = mixer_level.load();
    for (unsigned i = 0; i < 80; ++i) {
        left[i] = std::clamp<std::int64_t>(floor_shift(floor_shift(mixed[0][i],15) * level,14), -32768, 32767);
        right[i] = std::clamp<std::int64_t>(floor_shift(floor_shift(mixed[1][i],15) * level,14), -32768, 32767);
    }
}
}
namespace galaxy::platform {
void reset_native_dsp_voice(JASDsp::TChannel* channel) {
    voice_state[voice_index(channel)] = {};
}
void configure_native_dsp_wave(JASDsp::TChannel* channel, const JASWaveInfo& wave,
                               std::uint32_t aram_offset, std::uint32_t skip) {
    const auto index = voice_index(channel);
    if (wave.mSampleCount < 0 || (wave.mLoopFlags && (wave.mSampleLoopStart < 0 || wave.mSampleLoopEnd <= 0)))
        fail("native DSP invalid signed wave bounds");
    JasWavePlayback playback{wave.mFormat,std::uint32_t(wave.mSampleCount),wave.mLoopFlags != 0,
        wave.mLoopFlags ? std::uint32_t(wave.mSampleLoopStart) : 0,
        wave.mLoopFlags ? std::uint32_t(wave.mSampleLoopEnd) : 0,
        wave.mLoopFlags && wave.mFormat == 0 ? AfcHistory{wave.mpLastSample,wave.mpPenultSample} : AfcHistory{}};
    const auto end = playback.loop ? playback.loop_end : playback.samples;
    if (playback.loop && (playback.loop_start >= end || end > playback.samples))
        fail("native DSP invalid loop bounds");
    if (playback.format != 0 && playback.format != 2 && playback.format != 3)
        fail("native DSP unsupported wave format");
    std::uint64_t bytes = playback.format == 0 ? ((std::uint64_t(end) + 15) / 16) * 9 :
                                std::uint64_t(end) * (playback.format == 3 ? 2 : 1);
    if (bytes > UINT32_MAX) fail("native DSP wave extent overflows ARAM offsets");
    if (wave.mNativeStreamBytes) {
        const unsigned sample_bytes = playback.format == 3 ? 2 : 1;
        if ((playback.format != 2 && playback.format != 3) || wave.mNativeStreamBytes % sample_bytes || bytes > wave.mNativeStreamBytes)
            fail("native DSP invalid PCM stream allocation");
        bytes = wave.mNativeStreamBytes;
        playback.samples = bytes / sample_bytes;
    }
    Voice prepared;
    prepared.streaming = wave.mNativeStreamBytes != 0;
    prepared.control_end = end;
    prepared.playback = playback;
    prepared.aram_offset = aram_offset;
    prepared.cursor.emplace(assets::ByteView(audio_aram_span(aram_offset,bytes),bytes),playback,
                            assets::ByteView(state.adpcm,64));
    if (prepared.streaming && !playback.loop) prepared.cursor->set_pcm_window(false,0,end,end);
    if (playback.loop && skip == 1) skip = playback.loop_start;
    if (skip < end) for (std::uint32_t i = 0; i < skip; ++i) { s16 sample; prepared.cursor->read(sample); }
    prepared.exhausted = prepared.cursor->finished();
    voice_state[index] = prepared;
}
void configure_native_dsp_oscillator(JASDsp::TChannel* channel, std::uint32_t type) {
    const auto index = voice_index(channel);
    if (type != 0 && type != 1 && type != 3) fail("native DSP oscillator type is not implemented");
    Voice prepared;
    prepared.oscillator = int(type);
    voice_state[index] = prepared;
}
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
    state=State{}; for (auto& voice : voice_state) voice = {}; mixer_level.store(0x4000);
    JASDsp::CH_BUF=nullptr; JASDsp::FX_BUF=nullptr;
}
DspStartupStats native_dsp_stats() { return {state.booted,state.tables,state.total}; }
}
void DspBoot(void (*callback)(void*)) {
    if (state.booted) { owner(); if(state.callback!=callback)fail("DSP callback changed while active"); return; }
    if (!callback) fail("native DSP requires a completion callback");
    state=State{}; for (auto& voice : voice_state) voice = {}; state.booted=true;state.owner=std::this_thread::get_id();state.callback=callback;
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
    for (unsigned i=0;i<state.voices;++i) validate_voice(i);
    for (unsigned i=0;i<4;++i) validate_effect(i);
    render_subframe(state.left+state.completed*80,state.right+state.completed*80);
    ++state.completed;++state.total;state.group=0;if(state.completed==state.subframes)state.frame=false;
    state.mail=true;state.callback(nullptr);
    if(state.mail)fail("DSP callback did not consume its completion mail");
}
extern "C" u32 DSPCheckMailFromDSP() { owner();return state.mail?1:0; }
extern "C" u32 DSPReadMailFromDSP() { owner();if(!state.mail)fail("empty DSP mailbox read");state.mail=false;return 0xF355FF00; }
