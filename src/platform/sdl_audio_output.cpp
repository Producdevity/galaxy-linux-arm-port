#include "platform/sdl_audio_output.hpp"
#include <SDL.h>
#include "compat/native_heap.hpp"
#include <atomic>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <string>

namespace galaxy::platform {
struct SdlAudioOutput::Impl {
    SDL_AudioDeviceID device=0;
    AudioPull pull=nullptr;
    void* context=nullptr;
    std::atomic<unsigned> rate{0},peak{0},buffer{0};
    std::atomic<std::uint64_t> frames{0},nonzero{0},late{0};
    std::chrono::steady_clock::time_point last{};
    std::chrono::nanoseconds period{};
    static void callback(void* opaque,Uint8* bytes,int size) noexcept {
        auto& s=*static_cast<Impl*>(opaque);
        if(size<=0)return;
        const auto now=std::chrono::steady_clock::now();
        if(s.last!=std::chrono::steady_clock::time_point{}&&now-s.last>2*s.period)s.late.fetch_add(1,std::memory_order_relaxed);
        s.last=now;
        std::memset(bytes,0,static_cast<std::size_t>(size));
        if(size%4 || size/4>65536)std::terminate();
        auto* output=reinterpret_cast<std::int16_t*>(bytes);
        s.pull(s.context,output,static_cast<std::size_t>(size)/4);
        unsigned peak=0;std::uint64_t nonzero=0;
        for(int i=0;i<size/2;++i){const int value=output[i];if(value)++nonzero;const unsigned magnitude=value<0?-value:value;if(magnitude>peak)peak=magnitude;}
        auto old=s.peak.load(std::memory_order_relaxed);
        while(old<peak&&!s.peak.compare_exchange_weak(old,peak,std::memory_order_relaxed)){}
        s.frames.fetch_add(static_cast<unsigned>(size)/4,std::memory_order_relaxed);s.nonzero.fetch_add(nonzero,std::memory_order_relaxed);
    }
};
SdlAudioOutput::SdlAudioOutput(){
    galaxy::compat::HostAllocationScope host;impl_=std::make_unique<Impl>();
    if(SDL_InitSubSystem(SDL_INIT_AUDIO)){auto error=std::string("SDL audio initialization: ")+SDL_GetError();SDL_QuitSubSystem(SDL_INIT_AUDIO);throw std::runtime_error(error);}
}
SdlAudioOutput::~SdlAudioOutput(){close();SDL_QuitSubSystem(SDL_INIT_AUDIO);}
void SdlAudioOutput::close() noexcept {
    if(impl_->device){SDL_CloseAudioDevice(impl_->device);impl_->device=0;}
    impl_->pull=nullptr;impl_->context=nullptr;
}
void SdlAudioOutput::configure(unsigned rate,AudioPull pull,void* context){
    if((rate!=32028&&rate!=48043)||!pull||!context)throw std::invalid_argument("invalid native SDL audio format");
    close();auto& s=*impl_;s.pull=pull;s.context=context;s.rate=rate;s.peak=0;s.frames=0;s.nonzero=0;s.late=0;s.last={};
    SDL_AudioSpec desired{},obtained{};desired.freq=rate;desired.format=AUDIO_S16SYS;desired.channels=2;desired.samples=512;desired.callback=Impl::callback;desired.userdata=&s;
    s.device=SDL_OpenAudioDevice(nullptr,0,&desired,&obtained,0);
    if(!s.device){s.pull=nullptr;s.context=nullptr;throw std::runtime_error(std::string("SDL audio device: ")+SDL_GetError());}
    if(obtained.freq!=static_cast<int>(rate)||obtained.format!=AUDIO_S16SYS||obtained.channels!=2||!obtained.samples){close();throw std::runtime_error("SDL did not preserve native S16 stereo sample format");}
    s.period=std::chrono::nanoseconds(std::uint64_t(obtained.samples)*1000000000u/rate);
    s.buffer=obtained.samples;
    SDL_PauseAudioDevice(s.device,0);
}
SdlAudioStats SdlAudioOutput::stats()const{return {impl_->rate.load(),impl_->peak.load(),impl_->frames.load(),impl_->nonzero.load(),impl_->late.load(),impl_->buffer.load()};}
}
