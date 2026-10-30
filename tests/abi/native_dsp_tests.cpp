#include "platform/native_dsp.hpp"
#include "platform/native_game_memory.hpp"
#include <JSystem/JAudio2/JASDSPInterface.hpp>
#include <JSystem/JAudio2/JASWaveInfo.hpp>
#include <JSystem/JAudio2/JASChannel.hpp>
#include <algorithm>
#include <cstring>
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
    static_assert(sizeof(JASChannel::MixConfig)==2);
    for(auto value:std::array<std::array<u16,4>,4>{{{{0x150,1,5,0}},{{0x210,2,1,0}},{{0x352,3,5,2}},{{0x412,4,1,2}}}}){
        JASChannel::MixConfig config;config.whole=value[0];require(config.upper()==value[1]&&config.lower0()==value[2]&&config.lower1()==value[3],"primary mixer routes/pan/effect nibbles are native-endian independent");
    }
    const auto mixer_before=JASDsp::CH_BUF[0];
    for(unsigned method=0;method<4;++method){bool invalid=false;try{
        if(method==0)JASDsp::CH_BUF[0].setMixerInitVolume(6,0x1234);
        if(method==1)JASDsp::CH_BUF[0].setMixerVolume(6,0x1234);
        if(method==2)JASDsp::CH_BUF[0].setBusConnect(6,1);
        if(method==3)JASDsp::CH_BUF[0].setBusConnect(0,12);
    }catch(const std::invalid_argument&){invalid=true;}
        require(invalid&&std::memcmp(&mixer_before,&JASDsp::CH_BUF[0],sizeof(mixer_before))==0,"invalid mixer indices reject before touching channel or routing table");
    }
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
    const auto pcm_offset = ARAlloc(224);
    std::array<u8,200> pcm;
    for (unsigned i=0;i<100;++i) { const unsigned value=(i+1)*101; pcm[i*2]=value>>8; pcm[i*2+1]=value; }
    ARStartDMA(0,reinterpret_cast<uintptr_t>(pcm.data()),pcm_offset,pcm.size());
    auto prepare = [&](unsigned index,u32 offset,u8 format,u32 samples,bool looping=false,u32 loop_start=0,u32 loop_end=0,u32 stream_bytes=0) {
        auto& channel=JASDsp::CH_BUF[index]; channel.init(); channel.setFilterMode(0);
        JASWaveInfo info; info.mNativeStreamBytes=stream_bytes; info.mFormat=format; info.mSampleCount=samples; info.mLoopFlags=looping;
        info.mSampleLoopStart=loop_start; info.mSampleLoopEnd=loop_end; info.mpLastSample=info.mpPenultSample=0;
        channel.setWaveInfo(info,offset,0); channel.setPitch(4096);
        for(unsigned bus=0;bus<6;++bus){channel.setBusConnect(bus,0);channel.setMixerInitVolume(bus,0);}
        channel.setBusConnect(0,1); channel.setBusConnect(1,2);
        channel.setMixerInitVolume(0,16384); channel.setMixerInitVolume(1,-16384); channel.playStart();
    };
    auto subframe = [&] {
        left.fill(1234); right.fill(-1234);
        const auto before=completions;
        JASDsp::syncFrame(1,reinterpret_cast<uintptr_t>(left.data()+1),reinterpret_cast<uintptr_t>(right.data()+1)); release();
        require(completions==before+1,"active subframe publishes real completion mail");
        require(left[0]==1234&&left[81]==1234&&right[0]==-1234&&right[81]==-1234,"active subframe output canaries");
    };
    JASDsp::setDSPMixerLevel(1.0f);
    prepare(0,pcm_offset,3,100);
    JASDsp::CH_BUF[0].setPauseFlag(1); subframe();
    for(unsigned i=1;i<=80;++i)require(left[i]==0&&right[i]==0,"paused active voice emits no signal");
    require(JASDsp::CH_BUF[0]._70==s32(pcm_offset)&&JASDsp::CH_BUF[0]._74==100&&!JASDsp::CH_BUF[0].isFinish(),"pause preserves unread source/progress");
    JASDsp::CH_BUF[0].setPauseFlag(0); subframe();
    for(unsigned i=0;i<80;++i){const int value=(i+1)*101;require(left[i+1]==value/2&&right[i+1]==-(value+1)/2,"nonzero native PCM stereo phase and gain");}
    require(JASDsp::CH_BUF[0]._70==s32(pcm_offset+160)&&JASDsp::CH_BUF[0]._74==20&&JASDsp::CH_BUF[0]._64==0&&!JASDsp::CH_BUF[0]._8,"actual JAS unread/cache/ARAM progress");
    subframe();
    for(unsigned i=0;i<80;++i){const int value=i<20?(i+81)*101:0;require(left[i+1]==value/2&&right[i+1]==-(value+1)/2,"finite PCM finishes with bounded zero tail");}
    require(JASDsp::CH_BUF[0].isFinish()&&JASDsp::CH_BUF[0]._74==0&&JASDsp::CH_BUF[0]._70==s32(pcm_offset+200),"finite voice exposes real completion");
    JASDsp::CH_BUF[0].replyFinishRequest(); require(!JASDsp::CH_BUF[0].isActive()&&!JASDsp::CH_BUF[0].isFinish(),"primary completion acknowledgement");
    const auto half=[](std::int64_t v){return v/2-(v<0&&v%2!=0);};
    for(const std::array<s16,8> filter:{std::array<s16,8>{0x7fff},std::array<s16,8>{0x4000},std::array<s16,8>{-0x4000},
                                         std::array<s16,8>{15374,1581,10870,4702},std::array<s16,8>{0x7fff,0x7fff,0x7fff,0x7fff}}){
        prepare(0,pcm_offset,3,100);
        JASDsp::CH_BUF[0].setIIRFilterParam(const_cast<s16*>(filter.data()));JASDsp::CH_BUF[0].setFilterMode(0x20);
        const bool identity=filter[0]==0x7fff&&!filter[1]&&!filter[2]&&!filter[3];
        std::int64_t x1=0,x2=0,y1=0,y2=0;
        for(unsigned frame=0;frame<2;++frame){
            subframe();
            for(unsigned i=0;i<80;++i){
                const std::int64_t x=frame*80+i<100?std::int64_t(frame*80+i+1)*101:0;
                std::int64_t y=x;
                if(!identity){
                    const auto sum=filter[0]*x1+filter[1]*x2+filter[2]*y1+filter[3]*y2;
                    y=std::clamp<std::int64_t>(sum/32768-(sum<0&&sum%32768!=0),-32768,32767);
                    x2=x1;x1=x;y2=y1;y1=y;
                }
                require(left[i+1]==half(y)&&right[i+1]==half(-y),"voice biquad keeps its history across subframes, saturates and rounds down");
            }
            if(!frame)require(JASDsp::CH_BUF[0]._74==20,"filtered voice retains sample consumption");
        }
    }
    // Distortion, then FIR, then biquad, each against a reference with floor rounding.
    const auto floor_div=[](std::int64_t v,unsigned shift){const std::int64_t d=std::int64_t(1)<<shift;return v/d-(v<0&&v%d!=0);};
    struct Chain{s16 distortion;unsigned taps;std::array<s16,8> fir;std::array<s16,8> iir;};
    for(const Chain chain:{Chain{128,0,{},{}},Chain{64,0,{},{}},Chain{4096,0,{},{}},Chain{32767,0,{},{}},
                           Chain{0,8,{0x7fff},{}},Chain{0,8,{0x1000,0x1000,0x1000,0x1000,0x1000,0x1000,0x1000,0x1000},{}},
                           Chain{0,8,{-0x4000,0,0,0,0,0,0,0x7fff},{}},Chain{0,1,{0x4000},{}},
                           Chain{200,8,{0x2000,-0x1000,0,0x0800,0,0,0x3000,0x4000},{15374,1581,10870,4702}}}){
        prepare(0,pcm_offset,3,100);
        auto& channel=JASDsp::CH_BUF[0];
        if(chain.iir[0])channel.setIIRFilterParam(const_cast<s16*>(chain.iir.data()));
        if(chain.taps)channel.setFIR8FilterParam(const_cast<s16*>(chain.fir.data()));
        channel.setFilterMode((chain.iir[0]?0x20:0)|chain.taps);
        channel.setDistFilter(chain.distortion);
        std::int64_t dx=0,dy=0,bx1=0,bx2=0,by1=0,by2=0;std::array<std::int64_t,8> inputs{};
        for(unsigned frame=0;frame<2;++frame){
            subframe();
            for(unsigned i=0;i<80;++i){
                std::int64_t y=frame*80+i<100?std::int64_t(frame*80+i+1)*101:0;
                if(chain.distortion){const auto x=y;y=std::clamp<std::int64_t>(dy+floor_div((x-dx)*chain.distortion,7),-32768,32767);dx=x;dy=y;}
                if(chain.taps){
                    std::copy(inputs.begin()+1,inputs.end(),inputs.begin());inputs.back()=y;
                    std::int64_t sum=0;for(unsigned k=0;k<chain.taps;++k)sum+=chain.fir[k]*inputs[8-chain.taps+k];
                    y=std::clamp<std::int64_t>(floor_div(sum,15),-32768,32767);
                }
                if(chain.iir[0]){
                    const auto x=y,sum=chain.iir[0]*bx1+chain.iir[1]*bx2+chain.iir[2]*by1+chain.iir[3]*by2;
                    y=std::clamp<std::int64_t>(floor_div(sum,15),-32768,32767);bx2=bx1;bx1=x;by2=by1;by1=y;
                }
                require(left[i+1]==half(y)&&right[i+1]==half(-y),"voice distortion, FIR and biquad chain keeps history across subframes");
            }
        }
    }
    const auto afc_offset=ARAlloc(32); std::array<u8,18> afc; afc.fill(0x11);afc[0]=afc[9]=1;
    ARStartDMA(0,reinterpret_cast<uintptr_t>(afc.data()),afc_offset,afc.size());
    prepare(0,afc_offset,0,100,true,5,21); subframe();
    for(unsigned i=0;i<80;++i){const int value=i<21?i+1:6+(i-21)%16;require(left[i+1]==value/2&&right[i+1]==-(value+1)/2,"native AFC voice spans repeated nonaligned loops");}
    require(JASDsp::CH_BUF[0]._74+JASDsp::CH_BUF[0]._64==5&&!JASDsp::CH_BUF[0].isFinish(),"AFC cached and unread samples form actual remaining length");
    const auto loud_offset=ARAlloc(32);const u8 loud=127;
    ARStartDMA(0,reinterpret_cast<uintptr_t>(&loud),loud_offset,1);
    for(unsigned i=0;i<64;++i)prepare(i,loud_offset,2,1,true,0,1);
    subframe();
    for(unsigned i=1;i<=80;++i)require(left[i]==32767&&right[i]==-32768,"64 active voices mix in wide accumulators and saturate final output");
    for(unsigned i=0;i<64;++i)JASDsp::CH_BUF[i].init();
    const auto impulse_offset=ARAlloc(224);std::array<u8,200> impulse{};impulse[0]=0x20;
    ARStartDMA(0,reinterpret_cast<uintptr_t>(impulse.data()),impulse_offset,impulse.size());
    prepare(0,impulse_offset,3,100);JASDsp::CH_BUF[0].setPitch(2048);subframe();
    constexpr s16 impulse_left[]{0,-5,-42,424,2121,3285,2060,391,-43,0};
    constexpr s16 impulse_right[]{0,4,41,-425,-2121,-3286,-2060,-391,42,0};
    for(unsigned i=0;i<80;++i)require(left[i+1]==(i<10?impulse_left[i]:0)&&right[i+1]==(i<10?impulse_right[i]:0),"primary-table half-rate FIR impulse/negative rounding");
    require(JASDsp::CH_BUF[0]._74==60&&JASDsp::CH_BUF[0]._70==s32(impulse_offset+80)&&JASDsp::CH_BUF[0]._60==0,"fractional conversion publishes actual consumed source count");
    JASDsp::CH_BUF[0].init();
    const auto constant_offset=ARAlloc(32);const u8 constant[]{0x20,0};
    ARStartDMA(0,reinterpret_cast<uintptr_t>(constant),constant_offset,2);
    prepare(0,constant_offset,3,1,true,0,1);
    JASDsp::CH_BUF[0].setMixerVolume(0,8192);JASDsp::CH_BUF[0].setMixerVolume(1,-8192);subframe();
    require(left[1]==4070&&right[1]==-4071&&left[80]==2048&&right[80]==-2048,"direct volume ramp has exact signed endpoints");
    for(unsigned i=2;i<=80;++i)require(left[i]<=left[i-1]&&right[i]>=right[i-1],"direct gain ramp is monotonic");
    require(JASDsp::CH_BUF[0]._10[0][2]==8192&&JASDsp::CH_BUF[0]._10[1][2]==u16(-8192),"direct mixer commits current gains");
    subframe();for(unsigned i=1;i<=80;++i)require(left[i]==2048&&right[i]==-2048,"direct volume ramp continues without another ramp");
    prepare(0,constant_offset,3,1,true,0,1);
    auto& automatic=JASDsp::CH_BUF[0];automatic.initAutoMixer();automatic.setAutoMixer(16384,0,0,0,0);
    for(auto& bus:automatic._10)for(auto& word:bus)word=0xffff;
    subframe();
    for(unsigned i=0;i<80;++i)require(left[i+1]==s16(256*(i+1)/5)&&right[i+1]==0,"automatic left pan and 80-sample gain ramp ignore direct-mode fields");
    require(automatic._54==16384,"automatic mixer commits target gain for next subframe");
    automatic.setAutoMixer(16384,127,0,0,0);subframe();
    for(unsigned i=1;i<=80;++i)require(left[i]==0&&right[i]==4096,"automatic right-pan endpoint");
    automatic.setAutoMixer(16384,64,0,0,0);subframe();
    for(unsigned i=1;i<=80;++i)require(left[i]>2800&&left[i]<3000&&right[i]>2800&&right[i]<3000,"automatic equal-power central pan");
    automatic.setAutoMixer(16384,0,0,0,0);automatic.setPitch(4092);subframe();
    for(unsigned i=8;i<=80;++i)require(left[i]>=4090&&left[i]<=4100&&right[i]==0,"actual title ratio retains DC gain and stereo routing");
    require(automatic._60==3776,"actual title ratio keeps precise Q12 phase");
    for (bool auto_mix : {false,true}) {
        prepare(0,constant_offset,3,1,true,0,1);
        auto& stopped=JASDsp::CH_BUF[0];
        if (auto_mix) { stopped.initAutoMixer();stopped.setAutoMixer(16384,0,0,0,0);subframe(); }
        stopped.forceStop();subframe();
        require(stopped.isActive()&&stopped.isFinish()&&stopped.mForcedStop==1,
                "forced completion waits for primary JAS acknowledgement");
        require(left[1]>4000&&left[1]<4096&&left[80]==0&&right[80]==0,
                "forced stop has a bounded nonzero start and exact silent endpoint");
        for(unsigned i=2;i<=80;++i)require(left[i]<=left[i-1],"forced-stop envelope fades monotonically");
        const auto stopped_offset=stopped._70;subframe();
        for(unsigned i=1;i<=80;++i)require(left[i]==0&&right[i]==0,"finished forced voice stays silent");
        require(stopped._70==stopped_offset,"finished forced voice no longer consumes source");
        stopped.replyFinishRequest();require(!stopped.isActive()&&!stopped.isFinish(),"primary acknowledges forced completion");
        prepare(0,pcm_offset,3,100);subframe();
        require(!stopped.mForcedStop&&!stopped.isFinish()&&stopped._74==20&&left[1]==50,
                "primary reset safely reuses a forced-stop channel");
        prepare(0,pcm_offset,3,100);stopped.setPauseFlag(1);stopped.forceStop();subframe();
        require(stopped.isFinish()&&stopped._74==100&&stopped._70==s32(pcm_offset),
                "paused force stop completes without reading samples");
        for(unsigned i=1;i<=80;++i)require(left[i]==0&&right[i]==0,"paused forced voice emits no signal");
    }
    automatic.init();
    prepare(0,pcm_offset,3,80,false,0,0,200);subframe();
    require(JASDsp::CH_BUF[0].isFinish()&&JASDsp::CH_BUF[0]._74==0&&JASDsp::CH_BUF[0]._114==80,"finite stream respects declared prefix inside larger allocation");
    prepare(0,pcm_offset,3,100,true,0,100,200);subframe();
    auto& stream=JASDsp::CH_BUF[0];stream._74=5;stream._110=90;stream._114=100;subframe();
    for(unsigned i=0;i<80;++i){const int value=(i<5?i+81:91+(i-5)%10)*101;require(left[i+1]==value/2&&right[i+1]==-(value+1)/2,"native stream closes current prefix before future loop start");}
    require(stream._74==5&&stream._114==100,"stream publishes real remaining length without replacing future loop limit");
    stream._102=0;stream._74=3;subframe();
    for(unsigned i=0;i<80;++i){const int value=i<3?(i+96)*101:0;require(left[i+1]==value/2&&right[i+1]==-(value+1)/2,"stream can stop at shortened finite current window");}
    require(stream.isFinish()&&stream._74==0&&stream._114==100,"stream completion keeps control limit separate from current end");
    prepare(0,pcm_offset,3,80,true,0,80,200);subframe();
    stream._114=100;stream._74=20;subframe();
    for(unsigned i=0;i<80;++i){const int value=(i<20?i+81:i-19)*101;require(left[i+1]==value/2&&right[i+1]==-(value+1)/2,"stream ring grows only within explicit allocation");}
    require(stream._74==40&&stream._70==s32(pcm_offset+120),"stream growth preserves source position");
    prepare(0,pcm_offset,3,100,true,0,100,200);stream.setPitch(4092);subframe();
    require(stream._60==3776,"stream first converted phase");
    stream._74=6;stream._110=90;stream._114=100;subframe();
    require(stream._60==3456&&stream._74==6&&!stream.isFinish(),"dynamic stream controls retain FIR phase and actual source consumption");
    stream.init();
    // Effect line 0: one-subframe delay, a single 0.5 tap one sample back, returned to main left at 0.5.
    for(const u8 mode:{u8(1),u8(2)}){
        galaxy::platform::shutdown_native_dsp();JASDsp::boot(complete);JASDsp::initBuffer();JASDsp::setDSPMixerLevel(1.0f);
        JASDsp::FxlineConfig_ fx{mode,0,0,0x4000,11,0,0,1,{0,0,0,0,0,0,0,0x4000}};
        histories[0].fill(1234);histories[0][81]=-1234;
        JASDsp::setFXLine(0,histories[0].data()+1,&fx);
        prepare(0,pcm_offset,3,100);JASDsp::CH_BUF[0].setBusConnect(0,3);JASDsp::CH_BUF[0].setMixerInitVolume(1,0);
        subframe();
        for(unsigned i=0;i<80;++i)require(left[i+1]==0&&right[i+1]==0,"an effect send is silent until its delay elapses");
        std::array<int,80> sent;
        for(unsigned i=0;i<80;++i){sent[i]=(i+1)*101/2;require(histories[0][i+1]==sent[i],"an effect send is written to the line's history");}
        require(histories[0][0]==1234&&histories[0][81]==-1234,"effect history writes stay in their block");
        subframe();
        for(unsigned i=0;i<80;++i){
            // The returned block starts with the previous block's last eight samples, the filter's window.
            const int filtered=i?sent[i-1]/2:0,returned=mode==1?filtered:i<8?0:sent[i-8];
            require(left[i+1]==returned/2&&right[i+1]==0,"an effect returns its delayed block through the filter and output gain");
        }
    }
    {
        // Automatic mixing sends its front-left and front-right signal, scaled by the
        // reverb amount, to the inputs of effect lines 2 and 3.
        galaxy::platform::shutdown_native_dsp();JASDsp::boot(complete);JASDsp::initBuffer();JASDsp::setDSPMixerLevel(1.0f);
        JASDsp::FxlineConfig_ fx{1,0,0,0,0,0,0,1,{0x7fff}};
        for(unsigned line:{2u,3u}){histories[line].fill(1234);JASDsp::setFXLine(line,histories[line].data()+1,&fx);}
        prepare(0,pcm_offset,3,100);
        auto& automatic=JASDsp::CH_BUF[0];automatic.initAutoMixer();automatic.setAutoMixer(16384,0,0,64,0);
        require(automatic._52==0x4080,"primary reverb send encoding");
        subframe();
        for(unsigned i=0;i<80;++i){
            const auto expected=left[i+1]*0x4080/32768;
            require(std::abs(histories[2][i+1]-expected)<=1&&histories[3][i+1]==0,"automatic mixing sends front reverb to effect lines 2 and 3");
        }
        require(left[80]>0,"automatic reverb test has signal");
    }
    {
        // Oscillator programs: at pitch 4096 a square wave toggles every 16 output samples,
        // the quarter-duty one stays high for 8 of every 32, and the saw climbs 2048 a sample.
        const auto oscillator = [&](u32 type) -> JASDsp::TChannel& {
            galaxy::platform::shutdown_native_dsp();JASDsp::boot(complete);JASDsp::initBuffer();JASDsp::setDSPMixerLevel(1.0f);
            auto& channel=JASDsp::CH_BUF[0];channel.init();channel.setFilterMode(0);channel.setOscInfo(type);channel.setPitch(4096);
            for(unsigned bus=0;bus<6;++bus){channel.setBusConnect(bus,0);channel.setMixerInitVolume(bus,0);}
            channel.setBusConnect(0,1);channel.setMixerInitVolume(0,16384);channel.playStart();
            return channel;
        };
        auto& square=oscillator(0);
        for(unsigned block=0;block<2;++block){
            subframe();
            for(unsigned i=0;i<80;++i)require(left[i+1]==((block*80+i)/16%2?-8192:8192)&&right[i+1]==0,"square oscillator at half amplitude");
        }
        require(square._60==0&&!square.isFinish(),"square phase wraps after ten periods and keeps playing");
        square.forceStop();subframe();
        require(square.isFinish()&&left[1]!=0&&left[80]==0,"forced stop ramps an oscillator out and finishes it");
        oscillator(3);subframe();
        for(unsigned i=0;i<80;++i)require(left[i+1]==(i/8%4?-8192:8192),"quarter-duty square oscillator");
        oscillator(1);subframe();
        for(unsigned i=0;i<80;++i)require(left[i+1]==s16(u16(i*2048))/2,"saw oscillator at full scale");
        galaxy::platform::shutdown_native_dsp();JASDsp::boot(complete);JASDsp::initBuffer();
        bool undocumented=false;try{JASDsp::CH_BUF[0].setOscInfo(2);}catch(const std::runtime_error&){undocumented=true;}
        require(undocumented,"undocumented oscillator types are rejected");
        galaxy::platform::shutdown_native_dsp();JASDsp::boot(complete);JASDsp::initBuffer();
    }
    JASDsp::CH_BUF[0].init();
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
        if(kind==0)JASDsp::FX_BUF[0]._8=0x0dc8;
        if(kind==1)JASDsp::FX_BUF[0]._4=reinterpret_cast<s16*>(1);
        if(kind==2)JASDsp::FX_BUF[0]._0=4;
        if(kind==3)JASDsp::FX_BUF[0]._2=65;
        JASDsp::syncFrame(1,reinterpret_cast<uintptr_t>(left.data()+1),reinterpret_cast<uintptr_t>(right.data()+1));
        rejected=false;try{release();}catch(const std::runtime_error&){rejected=true;}
        require(rejected&&completions==baseline&&left[1]==1234,"mismatched or unsupported effects reject before output or completion");
    }
    galaxy::platform::shutdown_native_dsp();JASDsp::boot(complete);JASDsp::initBuffer();
    JASDsp::syncFrame(1,reinterpret_cast<uintptr_t>(left.data()+1),reinterpret_cast<uintptr_t>(right.data()+1));
    rejected=false;try{JASDsp::releaseHalt(1);}catch(const std::runtime_error&){rejected=true;}require(rejected&&completions==baseline,"voice-group ordering enforced");
    for(unsigned unsupported=0;unsupported<12;++unsupported){
        galaxy::platform::shutdown_native_dsp();JASDsp::boot(complete);JASDsp::initBuffer();
        if(unsupported>=8)prepare(0,pcm_offset,3,100,true,0,100,200);else prepare(0,pcm_offset,3,100);
        if(unsupported==0)JASDsp::CH_BUF[1].mIsActive=1;
        if(unsupported==1)JASDsp::CH_BUF[0].mPitch=0x8000;
        if(unsupported==2)JASDsp::CH_BUF[0].setAutoMixer(16384,64,1,0,0);
        if(unsupported==3)JASDsp::CH_BUF[0].setFilterMode(9);
        if(unsupported==4)JASDsp::CH_BUF[0]._10[0][3]=0x100;
        if(unsupported==5)JASDsp::CH_BUF[0].setBusConnect(0,7);
        if(unsupported==6)JASDsp::CH_BUF[0].mForcedStop=2;
        if(unsupported==7)JASDsp::CH_BUF[0]._8=0;
        if(unsupported>=8){JASDsp::CH_BUF[0]._8=0;JASDsp::CH_BUF[0]._64=0;JASDsp::CH_BUF[0]._74=100;}
        if(unsupported==8)JASDsp::CH_BUF[0]._74=101;
        if(unsupported==9)JASDsp::CH_BUF[0]._70=1;
        if(unsupported==10)JASDsp::CH_BUF[0]._64=1;
        if(unsupported==11)JASDsp::CH_BUF[0].setFilterMode(0x34);
        std::array<u8,sizeof(JASDsp::TChannel)> before_channel;std::memcpy(before_channel.data(),&JASDsp::CH_BUF[0],before_channel.size());
        left.fill(1234);right.fill(-1234);
        JASDsp::syncFrame(1,reinterpret_cast<uintptr_t>(left.data()+1),reinterpret_cast<uintptr_t>(right.data()+1));
        rejected=false;try{release();}catch(const std::runtime_error&){rejected=true;}
        require(rejected&&completions==baseline&&left[1]==1234&&right[1]==-1234&&std::memcmp(before_channel.data(),&JASDsp::CH_BUF[0],before_channel.size())==0,"unsupported processing rejects whole subframe before source/output advancement");
    }
    galaxy::platform::shutdown_native_dsp();JASDram=nullptr;root->destroy();require(galaxy::platform::release_game_arenas(),"teardown");
    std::puts("actual native JAS DSP idle output, effect lines, prepared voices and oscillators passed; unprepared voices and unsupported routing rejected");
}
