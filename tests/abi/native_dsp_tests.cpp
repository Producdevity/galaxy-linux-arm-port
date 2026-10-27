#include "platform/native_dsp.hpp"
#include "platform/native_game_memory.hpp"
#include <JSystem/JAudio2/JASDSPInterface.hpp>
#include <JSystem/JAudio2/JASHeapCtrl.hpp>
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <JSystem/JKernel/JKRSolidHeap.hpp>
#include <revolution/aralt.h>
#include <array>
#include <atomic>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace {
void require(bool ok,const char* why){if(!ok){std::fprintf(stderr,"native DSP: %s\n",why);std::abort();}}
unsigned completions=0;
void complete(void*){require(DSPCheckMailFromDSP()==1,"completion mail available");require(DSPReadMailFromDSP()==0xF355FF00,"actual JAS DSP completion word");++completions;}
void release(){for(unsigned i=0;i<4;++i)JASDsp::releaseHalt(i);}
}
int main(){
    alignas(64)static std::array<u8,8<<20> primary;alignas(64)static std::array<u8,32<<20> secondary;
    require(galaxy::platform::configure_game_arenas(primary.data(),primary.size(),secondary.data(),secondary.size()),"game arenas");galaxy::platform::create_game_root_heaps();ARInit(nullptr,0);
    auto* root=JKRHeap::sRootHeap;auto* heap=JKRSolidHeap::create(1<<20,root,false);require(heap,"real JAS audio heap");JASDram=heap;
    JASDsp::boot(complete);JASDsp::initBuffer();
    static_assert(sizeof(JASDsp::TChannel)==0x180);
    static_assert(offsetof(JASDsp::TChannel,_50)==0x50);
    for(unsigned bus=0;bus<6;++bus){JASDsp::CH_BUF[0].setBusConnect(bus,0);JASDsp::CH_BUF[0].setMixerInitVolume(bus,0x100+bus);}
    for(unsigned bus=0;bus<6;++bus)require(JASDsp::CH_BUF[0]._10[bus][1]==0x100+bus&&JASDsp::CH_BUF[0]._10[bus][2]==0x100+bus,"all six actual JAS mixer rows retain independent storage");
    require(galaxy::platform::native_dsp_stats().tables_ready,"real SDK startup table registration");
    require(reinterpret_cast<uintptr_t>(JASDsp::CH_BUF)>UINT32_MAX,"full-width channel table");
    std::array<s16,7*80+2> left,right;left.fill(1234);right.fill(-1234);
    JASDsp::syncFrame(7,reinterpret_cast<uintptr_t>(left.data()+1),reinterpret_cast<uintptr_t>(right.data()+1));
    for(unsigned i=0;i<7;++i)release();
    require(completions==7&&galaxy::platform::native_dsp_stats().completed_subframes==7,"JAS subframe interrupt progression");
    for(unsigned i=1;i<=7*80;++i)require(left[i]==0&&right[i]==0,"idle DSP stereo output");
    require(left.front()==1234&&left.back()==1234&&right.front()==-1234&&right.back()==-1234,"frame write bounds");
    constexpr unsigned history_samples=64*80;
    alignas(32) std::array<std::array<s16,history_samples+2>,4> histories;
    JASDsp::FxlineConfig_ config{1,0,0,0x7000,1,0,0,64,{0,0x1000,0,0,0,0,0x3fff,0}};
    for(unsigned i=0;i<4;++i){histories[i].fill(1234);histories[i].back()=-1234;config._4=i&1?0:0x7000;config._8=i&1?0x7000:0;
        JASDsp::setFXLine(i,histories[i].data()+1,&config);
        require(histories[i].front()==1234&&histories[i].back()==-1234,"actual effect initialization preserves span canaries");
    }
    std::atomic<bool> configuring{true};std::atomic<unsigned> edits{0};
    std::thread setter([&]{do{JASDsp::setFXLine(0,histories[0].data()+1,&config);++edits;}while(configuring.load());});
    while(!edits.load())std::this_thread::yield();
    left.fill(1234);right.fill(-1234);
    JASDsp::syncFrame(7,reinterpret_cast<uintptr_t>(left.data()+1),reinterpret_cast<uintptr_t>(right.data()+1));
    for(unsigned i=0;i<7;++i)release();
    configuring=false;setter.join();
    require(completions==14&&galaxy::platform::native_dsp_stats().completed_subframes==14,"enabled zero-history effects complete all actual subframes");
    for(unsigned i=1;i<=7*80;++i)require(left[i]==0&&right[i]==0,"zero-input effect fixed point produces exact stereo silence");
    for(const auto& history:histories){require(history.front()==1234&&history.back()==-1234,"effect history bounds unchanged");for(unsigned i=1;i<=history_samples;++i)require(history[i]==0,"zero effect histories remain zero");}
    require(left.front()==1234&&left.back()==1234&&right.front()==-1234&&right.back()==-1234,"effect output frame canaries");
    bool invalid=false;try{JASDsp::setFXLine(4,histories[0].data()+1,&config);}catch(const std::invalid_argument&){invalid=true;}require(invalid,"invalid effect line rejected before SDK access");
    invalid=false;auto oversized=config;oversized._C=UINT32_MAX;try{JASDsp::setFXLine(0,histories[0].data()+1,&oversized);}catch(const std::invalid_argument&){invalid=true;}require(invalid&&histories[0].front()==1234,"oversized history rejected before primary clear");
    const auto baseline=completions;
    left.fill(1234);right.fill(-1234);JASDsp::CH_BUF[0].mIsActive=1;
    JASDsp::syncFrame(1,reinterpret_cast<uintptr_t>(left.data()+1),reinterpret_cast<uintptr_t>(right.data()+1));
    bool rejected=false;try{release();}catch(const std::runtime_error&){rejected=true;}require(rejected&&completions==baseline&&left[1]==1234,"active voices reject without fake completion/output");
    galaxy::platform::shutdown_native_dsp();JASDsp::boot(complete);JASDsp::initBuffer();
    JASDsp::FX_BUF[0]._0=1;
    JASDsp::syncFrame(1,reinterpret_cast<uintptr_t>(left.data()+1),reinterpret_cast<uintptr_t>(right.data()+1));
    rejected=false;try{release();}catch(const std::runtime_error&){rejected=true;}require(rejected&&completions==baseline&&left[1]==1234,"effects reject without fake completion");
    for(unsigned kind=0;kind<4;++kind){
        galaxy::platform::shutdown_native_dsp();JASDsp::boot(complete);JASDsp::initBuffer();
        JASDsp::setFXLine(0,histories[0].data()+1,&config);
        if(kind==0)histories[0][17]=1;
        if(kind==1)JASDsp::FX_BUF[0]._4=reinterpret_cast<s16*>(1);
        if(kind==2)JASDsp::FX_BUF[0]._0=2;
        if(kind==3)JASDsp::FX_BUF[0]._2=65;
        JASDsp::syncFrame(1,reinterpret_cast<uintptr_t>(left.data()+1),reinterpret_cast<uintptr_t>(right.data()+1));
        rejected=false;try{release();}catch(const std::runtime_error&){rejected=true;}
        require(rejected&&completions==baseline&&left[1]==1234,"nonzero/mismatched/unsupported effects reject before output or completion");
    }
    galaxy::platform::shutdown_native_dsp();JASDsp::boot(complete);JASDsp::initBuffer();
    JASDsp::syncFrame(1,reinterpret_cast<uintptr_t>(left.data()+1),reinterpret_cast<uintptr_t>(right.data()+1));
    rejected=false;try{JASDsp::releaseHalt(1);}catch(const std::runtime_error&){rejected=true;}require(rejected&&completions==baseline,"voice-group ordering enforced");
    galaxy::platform::shutdown_native_dsp();JASDram=nullptr;root->destroy();require(galaxy::platform::release_game_arenas(),"teardown");
    std::puts("actual native JAS DSP idle and zero-history effects passed; active voices and nonzero histories rejected");
}
