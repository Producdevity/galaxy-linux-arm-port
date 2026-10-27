#include "graphics/native_gx_sdk.hpp"
#include <revolution/gx.h>
#undef gx
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <thread>

using namespace galaxy::gx;
namespace {
void require(bool value,const char* why) { if (!value) { std::fprintf(stderr,"texture copy: %s\n",why); std::abort(); } }
template<class F> void rejects(F function,const char* why) {
    bool rejected = false; try { function(); } catch (const std::exception&) { rejected = true; }
    require(rejected,why);
}
struct Sink : CommandSink {
    bool draw(const State&,const Draw&,MemoryReader&) override { throw std::runtime_error("unexpected primitive"); }
    bool bp_write(const State&,std::uint8_t,std::uint32_t) override { return true; }
    bool invalidate_vertices() override { return true; }
};
struct Backend : TextureCopyBackend {
    TextureCopy last;
    unsigned calls = 0;
    bool fail = false;
    void copy_texture(const TextureCopy& p,std::uint8_t* output,std::size_t capacity) override {
        if (fail) throw std::runtime_error("driver failure");
        std::vector<std::uint8_t> rgba(std::size_t(p.width)*p.height*4,255);
        encode_texture_copy(p,{rgba.data(),rgba.size()},output,capacity);
        last = p; ++calls;
    }
};
void state() {
    GXSetTexCopySrc(11,23,8,8); GXSetTexCopyDst(8,8,GX_TF_RGB5A3,GX_FALSE);
    GXSetPixelFmt(GX_PF_RGBA6_Z24,GX_ZC_LINEAR); GXSetCopyFilter(GX_FALSE,nullptr,GX_FALSE,nullptr);
    GXSetColorUpdate(GX_TRUE); GXSetAlphaUpdate(GX_TRUE); GXSetZMode(GX_TRUE,GX_LEQUAL,GX_TRUE);
}
void encoding() {
    TextureCopy p; p.width=4; p.height=4; p.stride=32; p.rgba6=true;
    const std::array<std::array<std::uint8_t,4>,4> colors{{{{255,0,0,255}},{{0,255,0,223}},{{0,0,255,0}},{{255,255,255,224}}}};
    std::array<std::uint8_t,64> rgba{};
    for (unsigned i=0;i<16;++i) std::copy(colors[i%4].begin(),colors[i%4].end(),rgba.begin()+i*4);
    alignas(32) std::array<std::uint8_t,128> output;
    for (unsigned format : {4u,5u,6u}) {
        p.format=format; p.stride=format==6?64:32; output.fill(0xa7);
        encode_texture_copy(p,{rgba.data(),rgba.size()},output.data()+32,64);
        const std::array<std::uint8_t,8> rgb565{{0xf8,0,7,0xe0,0,0x1f,0xff,0xff}};
        const std::array<std::uint8_t,8> rgb5a3{{0xfc,0,0x60,0xf0,0,0x0f,0xff,0xff}};
        const std::array<std::uint8_t,8> ar{{255,255,223,0,0,0,224,255}}, gb{{0,0,255,0,0,255,255,255}};
        for (unsigned row=0;row<4;++row) {
            const auto& expected=format==4?rgb565:format==5?rgb5a3:ar;
            require(std::equal(expected.begin(),expected.end(),output.begin()+32+row*8),"fixed canonical format bytes");
            if (format==6) require(std::equal(gb.begin(),gb.end(),output.begin()+64+row*8),"RGBA8 separate GB plane");
        }
        for (unsigned i=0;i<32;++i) require(output[i]==0xa7 && output[96+i]==0xa7,"copy canaries");
    }
    p.format=7; p.width=8; p.height=4; p.stride=32;
    std::array<std::uint8_t,128> alpha{};
    for (unsigned i=0;i<32;++i) alpha[i*4+3]=colors[i%4][3];
    output.fill(0xa7);encode_texture_copy(p,{alpha.data(),alpha.size()},output.data()+32,32);
    for (unsigned i=0;i<32;++i) require(output[32+i]==colors[i%4][3] && output[i]==0xa7 && output[64+i]==0xa7,"A8 bytes, 8x4 tile and canaries");
    p.rgba6=false;encode_texture_copy(p,{alpha.data(),alpha.size()},output.data()+32,32);
    for (unsigned i=0;i<32;++i) require(output[32+i]==255,"RGB8 A8 copy is opaque");
    p.width=4;p.height=4;
    p.format=5; p.stride=32; p.rgba6=false;
    encode_texture_copy(p,{rgba.data(),rgba.size()},output.data()+32,64);
    require(output[34]==0x83 && output[35]==0xe0 && output[36]==0x80 && output[37]==0x1f,"RGB8 copies have opaque alpha");
    p.width=8; p.height=8; p.stride=96; p.rgba6=true;
    std::vector<std::uint8_t> pattern(8*8*4,0);
    for (int y=0;y<8;++y) for (int x=0;x<8;++x) {
        auto* pixel=pattern.data()+((7-y)*8+x)*4; pixel[0]=x*16;pixel[1]=y*16;
    }
    alignas(32) std::array<std::uint8_t,224> tiles; tiles.fill(0xa7);
    encode_texture_copy(p,{pattern.data(),pattern.size()},tiles.data()+32,160);
    require(tiles[32]==0 && tiles[33]==0 && tiles[64]==4 && tiles[65]==0 &&
        tiles[128]==0 && tiles[129]==0x40 && tiles[160]==4 && tiles[161]==0x40,"tile order and top-to-bottom copy rows");
    for(unsigned i=0;i<32;++i) require(tiles[i]==0xa7 && tiles[96+i]==0xa7 && tiles[192+i]==0xa7,"tile-row padding and extent");
    rejects([&]{encode_texture_copy(p,{pattern.data(),pattern.size()},tiles.data()+32,159);},"short span rejected");
    p.width=7;rejects([&]{texture_copy_bytes(p);},"partial tiles explicitly unsupported");
}
void sdk() {
    Sink sink; Backend backend; NativeGx context(sink,{},nullptr,nullptr,nullptr,&backend);NativeGxBinding binding(context);
    state();
    alignas(32) std::array<std::uint8_t,320> output; output.fill(0xa7);
    auto lease=context.register_texture_storage(output.data()+32,256);require(bool(lease),"writable registration");
    auto readonly=context.register_source(output.data(),32,SourceEncoding::canonical_big_endian);
    rejects([&]{GXCopyTex(output.data(),GX_FALSE);},"read-only assets cannot become copy destinations");
    GXSetCopyClear({63,127,254,21},0x123456);GXSetColorUpdate(GX_FALSE);
    GXCopyTex(output.data()+64,GX_TRUE);
    require(backend.calls==1 && backend.last.x==11 && backend.last.y==23 && backend.last.width==8 && backend.last.stride==64,"actual SDK registers and interior destination");
    const auto& clear=*backend.last.clear;
    require(!clear.color_write && clear.alpha_write && clear.depth_write && clear.depth==0x123456 &&
        clear.rectangle.x==11 && clear.rectangle.y==425 && clear.tile[0]==std::array<std::uint8_t,4>{{60,125,255,20}},"copy clear color/masks/geometry");
    for(unsigned i=0;i<64;++i) require(output[i]==0xa7,"copy preserves header");
    for(unsigned i=192;i<output.size();++i) require(output[i]==0xa7,"copy preserves tail");
    std::array<std::uint8_t,2> bytes{};
    auto token=context.canonical_address(output.data()+64,128);require(context.copy(token,bytes.data(),2)&&bytes[0]==255&&bytes[1]==255,"copy result readable as canonical texture");
    rejects([&]{GXCopyTex(output.data()+65,GX_FALSE);},"unaligned destination rejected");
    rejects([&]{GXCopyTex(output.data()+192,GX_FALSE);},"copy beyond lease rejected");
    GXSetTexCopyDst(8,8,GX_CTF_A8,GX_FALSE);GXCopyTex(output.data()+32,GX_FALSE);
    require(backend.last.format==7 && backend.last.stride==32,"actual SDK A8 copy format and 8x4 tile stride");
    GXSetTexCopyDst(8,8,GX_TF_RGB5A3,GX_TRUE);rejects([&]{GXCopyTex(output.data()+32,GX_FALSE);},"half-scale not silently ignored");
    GXSetTexCopyDst(8,8,GX_TF_Z16,GX_FALSE);rejects([&]{GXCopyTex(output.data()+32,GX_FALSE);},"depth copy unsupported");
    GXSetTexCopyDst(8,8,GX_TF_IA8,GX_FALSE);rejects([&]{GXCopyTex(output.data()+32,GX_FALSE);},"unsupported conversion rejected");
    GXSetTexCopyDst(8,8,GX_TF_RGB5A3,GX_FALSE);
    const u8 filter[7]{8,8,10,12,10,8,8};GXSetCopyFilter(GX_FALSE,nullptr,GX_TRUE,filter);
    rejects([&]{GXCopyTex(output.data()+32,GX_FALSE);},"non-identity filter unsupported");
    GXSetCopyFilter(GX_FALSE,nullptr,GX_FALSE,nullptr);
    require(backend.calls==2 && context.error()==NativeError::none,"validation has no copy side effects");
    lease.reset();rejects([&]{GXCopyTex(output.data()+32,GX_FALSE);},"expired destination rejected");
    lease=context.register_texture_storage(output.data()+32,256);require(bool(lease),"lease replacement");
    backend.fail=true;rejects([&]{GXCopyTex(output.data()+32,GX_FALSE);},"backend error propagates");
    require(context.error()==NativeError::processing_exception,"driver failure latches GX context");
}
}
int main() { encoding();sdk();std::puts("Texture copy: fixed format bytes, tiling, bounds, actual SDK, writable leases, clear masks and failure passed"); }
