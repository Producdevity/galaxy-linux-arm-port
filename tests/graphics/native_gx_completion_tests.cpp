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
void check_callback_heap() { if (callback_heap) require(galaxy::compat::heap_allocation_enabled() && JKRHeap::getCurrentHeap()==callback_heap,"game callback allocation scope restored"); }
void sync(u16 token) { check_callback_heap(); events.push_back(0x10000+token); }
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
void driver_allocations() {
    void* arena = nullptr;
    require(!posix_memalign(&arena,64,2*1024*1024),"heap arena");
    require(galaxy::compat::configure_heap_arena(arena,2*1024*1024),"configure heap arena");
    auto* root=JKRExpHeap::createRoot(1,false);require(root,"root heap");
    auto* game=JKRExpHeap::create(16384,root,false);require(game,"small game heap");
    events.reserve(32);
    struct AllocatingBackend : GpuCompletionBackend {
        void wait_until_idle() override {
            require(!galaxy::compat::heap_allocation_enabled(),"GPU driver wait must use host allocations");
            auto* allocation=::operator new(16576);
            require(!JKRHeap::findFromRoot(allocation),"driver allocation cannot enter game arena");
            ::operator delete(allocation);
        }
    } backend;
    Sink sink;
    {
        NativeGx context(sink,{},&backend);NativeGxBinding binding(context);
        galaxy::compat::HeapAllocationScope allocation(game);
        const auto before=game->getFreeSize();callback_heap=game;
        GXSetDrawDoneCallback(done);GXSetDrawSyncCallback(sync);GXDrawDone();GXSetDrawSync(7);GXPixModeSync();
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
        require(events==std::vector<unsigned>{1,2,0x10013,2,0x20000,2,0x20000,2,2},"ordered done and synchronization boundaries");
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
    driver_allocations();
    std::puts("actual GX SDK completion ordering, callback ownership and backend failure passed");
}
