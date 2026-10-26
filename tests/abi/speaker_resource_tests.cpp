#include <Game/Speaker/SpkTable.hpp>
#include <Game/Speaker/SpkWave.hpp>
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <JSystem/JKernel/JKRFileLoader.hpp>
#include "assets/rarc.hpp"
#include "compat/native_heap.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

namespace{
void require(bool ok,const char* why){if(!ok){std::fprintf(stderr,"speaker: %s\n",why);std::abort();}}
struct Resource{
    JKRHeap* heap;void* data;
    Resource(JKRHeap* h,galaxy::assets::ByteView bytes):heap(h),data(h->alloc(bytes.size(),32)){require(data,"resource allocation");std::memcpy(data,bytes.data(),bytes.size());}
    ~Resource(){heap->free(data);}
};
void check(galaxy::assets::ByteView table,galaxy::assets::ByteView wave,JKRHeap* heap){
    Resource t(heap,table),w(heap,wave);SpkTable native;SpkWave pcm;native.setResource(t.data);pcm.setResource(w.data);
    require(native.mInitialized&&native.mResourceCount==table.be32(0),"native table count");
    for(unsigned i=0;i<table.be32(0);++i){
        const auto at=table.be32(4)+i*8;const auto* p=native.getParameters(i);
        require(p->mWaveID==table.be16(at)&&p->_2==table.u8(at+2)&&p->mVolume==table.u8(at+3)&&p->mReleaseTime==table.be16(at+4),"native speaker parameters");
        const auto name=table.be32(table.be32(8)+i*4);require(native.mNames[i]==table.cstring(name,table.size()-name),"native names");
    }
    std::size_t total=0;
    for(unsigned i=0;i<wave.be32(4);++i){
        const auto at=wave.be32(8+i*4),size=wave.be32(at);const auto* samples=pcm.getWave(i);
        require(pcm.getWaveSize(i)==size&&pcm.getLoopStartPos(i)==wave.be32(at+4)&&pcm.getLoopEndPos(i)==wave.be32(at+8),"wave length and loops");
        for(unsigned n=0;n<size/2;++n)require(static_cast<u16>(samples[n])==wave.be16(at+12+n*2),"every signed PCM sample preserved");total+=size/2;
    }
    require(!std::memcmp(t.data,table.data(),table.size())&&!std::memcmp(w.data,wave.data(),wave.size()),"canonical resources immutable");
    native.setResource(t.data);pcm.setResource(w.data);
    bool rejected=false;try{pcm.getWave(-1);}catch(const std::out_of_range&){rejected=true;}require(rejected,"invalid wave index");
    std::printf("speaker table %d entries, %u waves, %zu PCM samples and reload passed\n",native.mResourceCount,wave.be32(4),total);
}
}
int main(int argc,char** argv){
    alignas(64)static unsigned char arena[4<<20];require(galaxy::compat::configure_heap_arena(arena,sizeof(arena)),"arena");auto* root=JKRExpHeap::createRoot(-1,false);OSInitMutex(&JKRFileLoader::sVolumeListMutex);
    {
        const unsigned char table[]{0,0,0,1,0,0,0,16,0,0,0,24,0,0,0,0,0,0,3,127,1,2,0,0,0,0,0,28,'a',0};
        const unsigned char wave[]{0,0,0,32,0,0,0,1,0,0,0,12,0,0,0,8,255,255,255,255,255,255,255,255,0x80,0,0xff,0xff,0,0,0x7f,0xff};
        check({table,sizeof(table)},{wave,sizeof(wave)},root);
        if(argc==2){std::ifstream file(argv[1],std::ios::binary);require(bool(file),"original archive");std::vector<u8> bytes{std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};galaxy::assets::RarcView archive({bytes.data(),bytes.size()});check(archive.file(*archive.find("spktable.bct")),archive.file(*archive.find("spkwave.csw")),root);}
    }
    root->destroy();require(galaxy::compat::reset_heap_arena_configuration(),"teardown");
}
