#include "graphics/native_gx_sdk.hpp"
#include "compat/native_heap.hpp"
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <new>
#include <revolution/gx.h>
#undef gx
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <vector>
using namespace galaxy::gx;
namespace {
void require(bool ok,const char* why) { if(!ok) { std::fprintf(stderr,"completion: %s\n",why);std::abort(); } }
std::vector<unsigned> events;
JKRHeap* callback_heap = nullptr;
bool query_depth_in_callback=false;
void check_callback_heap() { if (callback_heap) require(galaxy::compat::heap_allocation_enabled() && JKRHeap::getCurrentHeap()==callback_heap,"game callback allocation scope restored"); }
void sync(u16 token) { check_callback_heap(); if(query_depth_in_callback){u32 depth=0;GXPeekZ(639,455,&depth);require(depth==0x123456,"callback depth result");check_callback_heap();} events.push_back(0x10000+token); }
void done() { check_callback_heap(); events.push_back(0x20000); }
struct Sink : CommandSink {
    bool draw(const State&,const Draw&,MemoryReader&) override { events.push_back(1);return true; }
    bool bp_write(const State&,std::uint8_t,std::uint32_t) override { return true; }
    bool invalidate_vertices() override { return true; }
};
struct Backend : GpuCompletionBackend {
    bool fail=false, abort=false;
    void wait_until_idle() override { events.push_back(2);if(abort)request_gpu_abort();if(fail)throw std::runtime_error("driver wait failed"); }
};
struct DepthBackend : EfbDepthBackend {
    unsigned calls=0;bool fail=false;
    std::uint32_t peek_depth(int x,int y) override {
        require(!galaxy::compat::heap_allocation_enabled(),"depth driver allocations use host scope");
        require(x==639&&y==455,"native depth coordinates retained");++calls;
        if(fail)throw std::runtime_error("depth read failed");
        return 0x123456;
    }
};
void depth_queries() {
    Sink sink;DepthBackend backend;std::uint32_t output=99;
    {
        NativeGx context(sink,{},nullptr,nullptr,nullptr,nullptr,&backend);NativeGxBinding binding(context);
        GXPeekZ(639,455,&output);require(output==0x123456&&backend.calls==1,"synchronous D24 result");
        for(unsigned type=0;type<3;++type){bool rejected=false;try{GXPeekZ(type==0?640:639,type==1?456:455,type==2?nullptr:&output);}catch(const std::invalid_argument&){rejected=true;}
            require(rejected&&output==0x123456&&backend.calls==1,"bad depth query cannot publish or call driver");}
        backend.fail=true;bool rejected=false;try{GXPeekZ(639,455,&output);}catch(const std::runtime_error&){rejected=true;}
        require(rejected&&output==0x123456&&context.error()==NativeError::processing_exception,"depth failure latches without result publication");
    }
    {NativeGx context(sink);NativeGxBinding binding(context);bool rejected=false;
     try{GXPeekZ(0,0,&output);}catch(const std::logic_error&){rejected=true;}
     require(rejected&&output==0x123456,"missing depth backend cannot fabricate a result");}
}
void deferred_draw_syncs() {
    struct Snapshots : GpuCompletionBackend, EfbDepthBackend, DisplayCopyBackend {
        int taken=0,selected=-1,released=0;
        void wait_until_idle() override { events.push_back(2); }
        std::uint32_t peek_depth(int,int) override { return selected<0?0xffffff:0x100000u+unsigned(selected); }
        int snapshot_depth() override { events.push_back(3); return taken++; }
        void select_depth_snapshot(int index) override { selected=index; }
        void release_depth_snapshot(int) override { ++released; }
        void copy_display(const DisplayCopy&, std::uint8_t*, std::size_t) override { events.push_back(4); }
    } backend;
    Sink sink; events.clear();
    std::vector<std::uint32_t> depths;
    static std::vector<std::uint32_t>* seen; seen=&depths;
    {
        NativeGx context(sink,{},&backend,nullptr,&backend,nullptr,&backend);NativeGxBinding binding(context);
        alignas(32) static std::uint8_t xfb[512];
        galaxy_gx_register_framebuffer(xfb, sizeof xfb);
        GXSetDispCopySrc(0, 0, 16, 16); GXSetDispCopyDst(16, 16); GXSetDispCopyYScale(1);
        GXSetDrawSyncCallback([](u16 token){ u32 z=0; GXPeekZ(1,2,&z); seen->push_back(z); events.push_back(0x10000+token); });
        GXSetDrawSync(5); GXSetDrawSync(6);
        require(events==std::vector<unsigned>{3,3} && depths.empty(),"callbacks wait for a later completion boundary");
        u32 live=0; GXPeekZ(1,2,&live); require(live==0xffffff,"peeks outside callbacks read the live EFB");
        GXDrawDone();
        require(events==std::vector<unsigned>{3,3,2} && depths.empty(),"the token frame's completion leaves its callbacks pending");
        GXCopyDisp(xfb, GX_FALSE);
        GXDrawDone();
        require(events==std::vector<unsigned>{3,3,2,4,2,0x10005,0x10006} && depths==std::vector<std::uint32_t>{0x100000,0x100001},
                "a later frame's completion runs callbacks in token order against their own snapshots");
        require(backend.released==2 && backend.selected==-1,"snapshots are released and live reads restored");
        GXDrawDone();
        require(events.size()==8,"callbacks run once");
    }
}
void snapshot_peeks() {
    struct Snapshots : GpuCompletionBackend, EfbDepthBackend, DisplayCopyBackend {
        int taken=0,peeks=0;
        void wait_until_idle() override {}
        std::uint32_t peek_depth(int,int) override { ++peeks; return 0xffffff; }
        int snapshot_depth() override { return taken++; }
        bool peek_depth_snapshot(int index,int x,int y,std::uint32_t& value) const override {
            if(index==1)return false;
            value=0x200000u+unsigned(x+y);return true;
        }
        void copy_display(const DisplayCopy&, std::uint8_t*, std::size_t) override {}
    } backend;
    Sink sink;
    std::vector<std::uint32_t> depths;
    static std::vector<std::uint32_t>* seen; seen=&depths;
    {
        NativeGx context(sink,{},&backend,nullptr,&backend,nullptr,&backend);NativeGxBinding binding(context);
        alignas(32) static std::uint8_t xfb[512];
        galaxy_gx_register_framebuffer(xfb, sizeof xfb);
        GXSetDispCopySrc(0, 0, 16, 16); GXSetDispCopyDst(16, 16); GXSetDispCopyYScale(1);
        GXSetDrawSyncCallback([](u16){ u32 z=0; GXPeekZ(1,2,&z); seen->push_back(z); });
        GXSetDrawSync(5); GXSetDrawSync(6);
        GXDrawDone(); GXCopyDisp(xfb, GX_FALSE); GXDrawDone();
        require(depths==std::vector<std::uint32_t>{0x200003,0xffffff} && backend.peeks==1,
                "ready snapshots answer callback peeks directly; others peek through the backend");
        u32 live=0; GXPeekZ(1,2,&live);
        require(live==0xffffff && backend.peeks==2,"peeks outside callbacks read the live EFB");
    }
}
void driver_allocations() {
    void* arena = nullptr;
    require(!posix_memalign(&arena,64,2*1024*1024),"heap arena");
    require(galaxy::compat::configure_heap_arena(arena,2*1024*1024),"configure heap arena");
    auto* root=JKRExpHeap::createRoot(1,false);require(root,"root heap");
    auto* game=JKRExpHeap::create(16384,root,false);require(game,"small game heap");
    events.reserve(32);
    struct AllocatingBackend : GpuCompletionBackend, EfbDepthBackend {
        std::uint32_t peek_depth(int,int) override {wait_until_idle();return 0x123456;}
        void wait_until_idle() override {
            require(!galaxy::compat::heap_allocation_enabled(),"GPU driver wait must use host allocations");
            auto* allocation=::operator new(16576);
            require(!JKRHeap::findFromRoot(allocation),"driver allocation cannot enter game arena");
            ::operator delete(allocation);
        }
    } backend;
    Sink sink;
    {
        NativeGx context(sink,{},&backend,nullptr,nullptr,nullptr,&backend);NativeGxBinding binding(context);
        galaxy::compat::HeapAllocationScope allocation(game);
        const auto before=game->getFreeSize();callback_heap=game;
        GXSetDrawDoneCallback(done);GXSetDrawSyncCallback(sync);GXDrawDone();query_depth_in_callback=true;GXSetDrawSync(7);query_depth_in_callback=false;GXPixModeSync();
        check_callback_heap();callback_heap=nullptr;
        require(game->getFreeSize()==before,"driver waits preserve game heap capacity");
    }
    game->destroy();root->destroy();std::free(arena);
}
}
int main() {
    Sink sink; Backend backend;
    {
        NativeGx context(sink,{},&backend); NativeGxBinding binding(context);
        require(GXSetDrawSyncCallback(sync)==nullptr&&GXSetDrawDoneCallback(done)==nullptr,"initial callback registration");
        GXClearVtxDesc();GXSetVtxDesc(GX_VA_POS,GX_DIRECT);GXSetVtxAttrFmt(GX_VTXFMT0,GX_VA_POS,GX_POS_XYZ,GX_F32,0);
        GXBegin(GX_POINTS,GX_VTXFMT0,1);GXPosition3f32(0,0,0);GXEnd();GXSetDrawSync(19);
        require(events==std::vector<unsigned>{1,2,0x10013},"token callback follows draw and real completion backend");
        GXDrawDone();GXSetDrawDone();GXPixModeSync();GXTexModeSync();
        // Pixel/texture mode syncs order GPU work only; they never wait for completion.
        require(events==std::vector<unsigned>{1,2,0x10013,2,0x20000,2,0x20000},"ordered done and synchronization boundaries");
        require(GXSetDrawSyncCallback(nullptr)==sync&&GXSetDrawDoneCallback(nullptr)==done,"callback replacement returns previous");
        GXFifoObj fifo{};require(GXGetCPUFifo(&fifo)==GX_FALSE,"no invented hardware FIFO pointers");
    }
    events.clear();
    {
        NativeGx context(sink,{},&backend);NativeGxBinding binding(context);GXSetDrawSyncCallback(sync);backend.fail=true;
        bool rejected=false;try{GXSetDrawSync(27);}catch(const std::runtime_error&){rejected=true;}
        require(rejected&&events==std::vector<unsigned>{2}&&context.error()==NativeError::processing_exception,"failed GPU wait never publishes callback and latches failure");
    }
    events.clear(); backend.fail=false; backend.abort=true;
    {
        NativeGx context(sink,{},&backend);NativeGxBinding binding(context);GXSetDrawSyncCallback(sync);
        bool rejected=false;try{GXSetDrawSync(31);}catch(const std::runtime_error&){rejected=true;}
        require(rejected&&events==std::vector<unsigned>{2}&&context.error()==NativeError::processing_exception,"watchdog abort never publishes token and remains on owner thread");
    }
    events.clear();
    {
        NativeGx context(sink);NativeGxBinding binding(context);GXSetDrawDoneCallback(done);
        bool rejected=false;try{GXDrawDone();}catch(const std::logic_error&){rejected=true;}
        require(rejected&&events.empty(),"missing backend cannot report successful GPU completion");
    }
    depth_queries(); driver_allocations(); deferred_draw_syncs(); snapshot_peeks();
    std::puts("actual GX SDK completion ordering, callback ownership and backend failure passed");
}
