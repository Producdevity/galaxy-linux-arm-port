#include "graphics/native_gx_sdk.hpp"
#include "graphics/gx_texture.hpp"
#include "compat/native_heap.hpp"
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <JSystem/JUtility/JUTTexture.hpp>
#undef gx
#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
using namespace galaxy::gx;
namespace {
void require(bool ok,const char* why){if(!ok){std::fprintf(stderr,"runtime texture: %s\n",why);std::abort();}}
struct Sink:CommandSink {
    bool draw(const State&,const Draw&,MemoryReader&)override{return true;}
    bool bp_write(const State&,std::uint8_t,std::uint32_t)override{return true;}
    bool invalidate_vertices()override{return true;}
};
}
int main(){
    alignas(64) static std::array<u8,8*1024*1024> arena;
    require(galaxy::compat::configure_heap_arena(arena.data(),arena.size()),"arena");
    auto* root=JKRExpHeap::createRoot(1,false);require(root,"root");
    Sink sink;NativeGx context(sink);NativeGxBinding binding(context);
    const auto before=root->getTotalFreeSize();std::uint32_t previous=0;
    std::shared_ptr<const TextureSnapshot> snapshot;
    for(unsigned pass=0;pass<3;++pass){
        {
            galaxy::compat::HeapAllocationScope game(root);
            JUTTexture texture(16,8,GX_TF_RGB565);
            require(texture.getWidth()==16&&texture.getHeight()==8&&texture.getCaptureFlag(),"actual JUTTexture metadata");
            require(context.source_count()==1&&context.source_bytes()==256,"exact image lease");
            texture.mImage[0]=0xf8;texture.mImage[1]=0;
            texture.load(GX_TEXMAP0);require(context.finish(),"actual SDK texture bind");
            const auto token=context.state().bp(0x94)<<5;
            require(token&&token!=previous,"allocation reuse receives a fresh token");previous=token;
            {galaxy::compat::HostAllocationScope host;
             auto capture=capture_texture(context.state(),0,context);require(bool(capture),"owned image capture");snapshot=capture.snapshot;}
            require(snapshot->levels()[0].rgba[0]==255&&snapshot->levels()[0].rgba[1]==0,"canonical RGB565 bytes");
        }
        require(context.source_count()==0&&context.source_bytes()==0&&root->getTotalFreeSize()==before,"destruction unregisters image and releases all game allocations");
        std::array<u8,1> byte{};require(!context.copy(previous,byte.data(),1),"retired texture token is unreadable");
        require(snapshot->levels()[0].rgba[0]==255,"captured image outlives original allocation");
    }
    {
        galaxy::compat::HeapAllocationScope game(root);
        (void)new JUTTexture(16,8,GX_TF_RGB565);
        require(context.source_count()==1,"live arena-owned texture");
    }
    root->freeAll();require(context.source_count()==0&&root->getTotalFreeSize()==before,"heap disposal unregisters images before their storage expires");
    bool rejected=false;try{JUTTexture invalid(0,8,GX_TF_RGB565);}catch(const std::invalid_argument&){rejected=true;}require(rejected,"invalid dimensions reject before allocation");
    root->destroy();require(galaxy::compat::reset_heap_arena_configuration(),"arena shutdown");
    require(snapshot->levels()[0].rgba[0]==255,"platform snapshot remains valid after entire game arena lifetime");
    std::puts("actual runtime textures: exact leases, canonical pixels, reuse, snapshots and heap disposal passed");
}
