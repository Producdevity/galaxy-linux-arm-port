#include "platform/sdl_audio_output.hpp"
#include <SDL.h>
#include "compat/native_heap.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace galaxy::platform {
struct SdlAudioOutput::Impl {
    SDL_AudioDeviceID device=0;
    AudioPull pull=nullptr;
    void* context=nullptr;
    std::atomic<unsigned> rate{0},peak{0},buffer{0};
    std::atomic<std::uint64_t> frames{0},nonzero{0},late{0};
    std::thread feeder;
    std::atomic<bool> feeding{false};
    void produce(std::vector<std::int16_t>& slice) noexcept {
        std::fill(slice.begin(),slice.end(),std::int16_t{});
        pull(context,slice.data(),slice.size()/2);
        unsigned high=0;std::uint64_t count=0;
        for(const int value:slice){if(value)++count;const unsigned magnitude=value<0?-value:value;if(magnitude>high)high=magnitude;}
        auto old=peak.load(std::memory_order_relaxed);
        while(old<high&&!peak.compare_exchange_weak(old,high,std::memory_order_relaxed)){}
        frames.fetch_add(slice.size()/2,std::memory_order_relaxed);nonzero.fetch_add(count,std::memory_order_relaxed);
        if(SDL_QueueAudio(device,slice.data(),static_cast<Uint32>(slice.size()*2)))std::terminate();
    }
    // The game's DMA completions must stay evenly spaced: a device that takes its whole buffer at
    // once (2048 or more frames on some firmware) would otherwise complete several DMA buffers back
    // to back, faster than the DSP renders them. One ~5 ms slice is queued per tick; the queue holds
    // the device buffer plus four slices, which also absorbs device/steady clock drift.
    void feed() noexcept {
        SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
        const unsigned hz=rate.load(),size=hz/200;
        const std::size_t device_frames=buffer.load(),target=device_frames+4*size,high=device_frames+8*size;
        std::vector<std::int16_t> slice;
        {galaxy::compat::HostAllocationScope host;slice.resize(size*2);}
        const auto tick=std::chrono::nanoseconds(std::uint64_t(size)*1000000000u/hz);
        while(feeding.load(std::memory_order_acquire)&&SDL_GetQueuedAudioSize(device)/4<target)produce(slice);
        auto next=std::chrono::steady_clock::now()+tick;
        while(feeding.load(std::memory_order_acquire)){
            std::this_thread::sleep_until(next);
            const auto now=std::chrono::steady_clock::now();
            next=now-next>4*tick?now+tick:next+tick;
            std::size_t queued=SDL_GetQueuedAudioSize(device)/4;
            if(!queued)late.fetch_add(1,std::memory_order_relaxed);
            if(queued>high)continue;
            produce(slice);queued+=size;
            while(queued<size*2&&feeding.load(std::memory_order_acquire)){produce(slice);queued+=size;}
        }
    }
};
SdlAudioOutput::SdlAudioOutput(){
    galaxy::compat::HostAllocationScope host;impl_=std::make_unique<Impl>();
    if(SDL_InitSubSystem(SDL_INIT_AUDIO)){auto error=std::string("SDL audio initialization: ")+SDL_GetError();SDL_QuitSubSystem(SDL_INIT_AUDIO);throw std::runtime_error(error);}
}
SdlAudioOutput::~SdlAudioOutput(){close();SDL_QuitSubSystem(SDL_INIT_AUDIO);}
void SdlAudioOutput::close() noexcept {
    impl_->feeding.store(false,std::memory_order_release);
    if(impl_->feeder.joinable())impl_->feeder.join();
    if(impl_->device){SDL_CloseAudioDevice(impl_->device);impl_->device=0;}
    impl_->pull=nullptr;impl_->context=nullptr;
}
void SdlAudioOutput::configure(unsigned rate,AudioPull pull,void* context){
    if((rate!=32028&&rate!=48043)||!pull||!context)throw std::invalid_argument("invalid native SDL audio format");
    close();auto& s=*impl_;s.pull=pull;s.context=context;s.rate=rate;s.peak=0;s.frames=0;s.nonzero=0;s.late=0;
    SDL_AudioSpec desired{},obtained{};desired.freq=rate;desired.format=AUDIO_S16SYS;desired.channels=2;desired.samples=512;
    s.device=SDL_OpenAudioDevice(nullptr,0,&desired,&obtained,0);
    if(!s.device){s.pull=nullptr;s.context=nullptr;throw std::runtime_error(std::string("SDL audio device: ")+SDL_GetError());}
    if(obtained.freq!=static_cast<int>(rate)||obtained.format!=AUDIO_S16SYS||obtained.channels!=2||!obtained.samples){close();throw std::runtime_error("SDL did not preserve native S16 stereo sample format");}
    s.buffer=obtained.samples;
    s.feeding.store(true,std::memory_order_release);
    s.feeder=std::thread([&s]{s.feed();});
    SDL_PauseAudioDevice(s.device,0);
}
SdlAudioStats SdlAudioOutput::stats()const{return {impl_->rate.load(),impl_->peak.load(),impl_->frames.load(),impl_->nonzero.load(),impl_->late.load(),impl_->buffer.load()};}
}
