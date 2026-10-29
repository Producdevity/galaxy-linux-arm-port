#include "platform/native_ai.hpp"
#include "platform/native_threads.hpp"
#include "compat/native_heap.hpp"
#include <revolution/os.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using galaxy::platform::AudioBackend;
struct State {
    AudioBackend& backend;
    std::thread::id owner=std::this_thread::get_id();
    std::mutex data, control;
    bool initialized=false, running=false, configuring=false, failed=false;
    unsigned rate=0;
    std::uintptr_t address=0;
    std::shared_ptr<const std::vector<std::int16_t>> pending, active;
    // pending was programmed after the active buffer started; otherwise the next
    // transfer would replay it, as the hardware does when software is late.
    bool fresh=false;
    std::condition_variable programmed;
    std::size_t offset=0;
    std::uint64_t generation=0, frames=0, completions=0, waits=0, repeats=0, wait_us=0;
    AIDCallback callback=nullptr;
    std::exception_ptr failure;
    explicit State(AudioBackend& value):backend(value){}
};
std::atomic<State*> bound{nullptr};
std::mutex binding_mutex;
thread_local bool on_pull=false;
class Gate {
    BOOL previous=OSDisableInterrupts();
public:
    ~Gate(){OSRestoreInterrupts(previous);}
};
State& state(){auto* s=bound.load(std::memory_order_acquire);if(!s)throw std::logic_error("native AI backend required");return *s;}
void ready(State& s){if(s.failure)std::rethrow_exception(s.failure);if(!s.initialized||s.configuring)throw std::logic_error("native AI is not initialized or is reconfiguring");}
void control_allowed(){if(on_pull||galaxy::platform::thread_in_critical_section())throw std::logic_error("audio device control inside native critical section or callback");}
void pull(void* opaque,std::int16_t* output,std::size_t frames) noexcept {
    auto& s=*static_cast<State*>(opaque);
    if(!output || frames>65536)std::terminate();
    std::fill_n(output,frames*2,std::int16_t{});
    if(on_pull)std::terminate();
    on_pull=true;
    try {
        std::size_t written=0;
        while(written<frames){
            std::shared_ptr<const std::vector<std::int16_t>> source;
            std::size_t offset,count;std::uint64_t generation;
            {
                std::unique_lock<std::mutex> lock(s.data);
                if(!s.running||s.failed||s.configuring)break;
                source=s.active;
                if(!source||source->empty())throw std::logic_error("active audio DMA has no samples");
                offset=s.offset;count=std::min(frames-written,source->size()/2-offset);
                generation=s.generation;s.offset+=count;s.frames+=count;
            }
            // The primary JAS imixcopy places right then left in the AI buffer.
            for(std::size_t i=0;i<count;++i){output[(written+i)*2]=(*source)[(offset+i)*2+1];output[(written+i)*2+1]=(*source)[(offset+i)*2];}
            written+=count;
            if(offset+count==source->size()/2){
                AIDCallback callback=nullptr;
                {
                    std::unique_lock<std::mutex> lock(s.data);
                    if(s.running&&s.generation==generation&&!s.fresh){
                        // A late audio thread gets part of the device buffer's slack before a repeat.
                        const auto start=std::chrono::steady_clock::now();
                        ++s.waits;
                        s.programmed.wait_for(lock,std::chrono::milliseconds(12),[&]{return s.fresh||!s.running||s.failed||s.configuring;});
                        s.wait_us+=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count());
                        if(!s.fresh)++s.repeats;
                    }
                    // The next block latches before the completion interrupt, as the DMA does,
                    // so a buffer programmed from the callback waits for the following transfer.
                    if(s.running&&s.generation==generation){s.active=s.pending;s.offset=0;s.fresh=false;++s.completions;callback=s.callback;}
                }
                Gate gate;
                if(callback)callback();
            }
        }
    }catch(...){std::lock_guard<std::mutex> lock(s.data);s.failed=true;s.running=false;s.failure=std::current_exception();std::fill_n(output,frames*2,std::int16_t{});}
    on_pull=false;
}
void configure(State& s,unsigned rate){
    control_allowed();
    galaxy::compat::HostAllocationScope host;
    {std::lock_guard<std::mutex> lock(s.data);s.configuring=true;}
    s.programmed.notify_all();
    try {
        // JASDriver uses nominal rate * 1.0008897. SDL requires integer Hz.
        s.backend.configure(rate?48043u:32028u,pull,&s);
        std::lock_guard<std::mutex> lock(s.data);s.rate=rate;s.initialized=true;s.configuring=false;
    }catch(...){
        s.backend.close();
        std::lock_guard<std::mutex> lock(s.data);s.failed=true;s.running=false;s.configuring=false;s.failure=std::current_exception();throw;
    }
}
}
namespace galaxy::platform {
struct NativeAiBinding::Impl : State { explicit Impl(AudioBackend& backend):State(backend){} };
NativeAiBinding::NativeAiBinding(AudioBackend& backend){
    galaxy::compat::HostAllocationScope host;impl_=std::make_unique<Impl>(backend);
    std::lock_guard<std::mutex> lock(binding_mutex);if(bound.load())throw std::logic_error("native AI already bound");bound.store(impl_.get(),std::memory_order_release);
}
void stop_native_ai() noexcept {
    auto* s=bound.load(std::memory_order_acquire);if(!s)return;
    if(on_pull||s->owner!=std::this_thread::get_id()||thread_in_critical_section())std::terminate();
    galaxy::compat::HostAllocationScope host;
    std::lock_guard<std::mutex> control(s->control);
    {Gate gate;std::lock_guard<std::mutex> lock(s->data);s->running=false;s->initialized=false;s->configuring=true;++s->generation;s->callback=nullptr;}
    s->programmed.notify_all();
    s->backend.close();
    std::lock_guard<std::mutex> lock(s->data);s->initialized=false;s->configuring=false;s->failed=false;s->failure={};s->active.reset();s->pending.reset();s->address=0;s->offset=0;
}
NativeAiBinding::~NativeAiBinding(){stop_native_ai();std::lock_guard<std::mutex> lock(binding_mutex);bound.store(nullptr,std::memory_order_release);}
AiStats native_ai_stats(){auto& s=state();std::lock_guard<std::mutex> lock(s.data);return {s.initialized,s.running,s.failed,s.rate,s.frames,s.completions,s.waits,s.repeats,s.wait_us};}
}
extern "C" {
void AIInit(u8* stack){
    auto& s=state();control_allowed();std::lock_guard<std::mutex> control(s.control);
    {std::lock_guard<std::mutex> lock(s.data);if(s.failure)std::rethrow_exception(s.failure);if(s.initialized)return;}
    if(stack)throw std::invalid_argument("native AI does not use a console interrupt stack");configure(s,0);
}
void AISetDSPSampleRate(u32 rate){
    auto& s=state();control_allowed();std::lock_guard<std::mutex> control(s.control);
    {std::lock_guard<std::mutex> lock(s.data);ready(s);if(rate>1)throw std::invalid_argument("invalid AI sample-rate selector");if(rate==s.rate)return;if(s.running)throw std::logic_error("change AI sample rate only while DMA stopped");}
    configure(s,rate);
}
AIDCallback AIRegisterDMACallback(AIDCallback cb){auto& s=state();Gate gate;std::lock_guard<std::mutex> lock(s.data);ready(s);auto previous=s.callback;s.callback=cb;return previous;}
void AIInitDMA(uintptr_t address,u32 bytes){
    auto& s=state();
    if(!address||(address&31)||!bytes||(bytes&31)||bytes>0x7fff*32u||bytes>UINTPTR_MAX-address)throw std::invalid_argument("invalid native AI DMA span");
    {std::lock_guard<std::mutex> lock(s.data);ready(s);}
    galaxy::compat::HostAllocationScope host;galaxy::platform::CancellationDeferral defer;
    auto data=std::make_shared<std::vector<std::int16_t>>(bytes/2);std::memcpy(data->data(),reinterpret_cast<const void*>(address),bytes);
    {Gate gate;std::lock_guard<std::mutex> lock(s.data);ready(s);s.address=address;s.pending=std::move(data);s.fresh=true;}
    s.programmed.notify_all();
}
void AIStartDMA(){auto& s=state();Gate gate;std::lock_guard<std::mutex> lock(s.data);ready(s);if(!s.pending)throw std::logic_error("AI DMA buffer required");if(!s.running){s.running=true;s.active=s.pending;s.offset=0;s.fresh=false;++s.generation;}}
void AIStopDMA(){auto& s=state();{Gate gate;std::lock_guard<std::mutex> lock(s.data);ready(s);s.running=false;s.active.reset();s.offset=0;++s.generation;}s.programmed.notify_all();}
uintptr_t AIGetDMAStartAddr(){auto& s=state();std::lock_guard<std::mutex> lock(s.data);ready(s);return s.address;}
u32 AIGetDMALength(){auto& s=state();std::lock_guard<std::mutex> lock(s.data);ready(s);return s.pending?static_cast<u32>(s.pending->size()*2):0;}
}
