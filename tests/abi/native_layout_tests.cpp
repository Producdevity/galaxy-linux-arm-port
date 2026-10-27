#include "graphics/gx_draw.hpp"
#include "native_charwriter_fixture.hpp"
#include "assets/brlyt.hpp"
#include "assets/brlan.hpp"
#include "assets/tpl.hpp"
#include "assets/brfnt.hpp"
#include "assets/yaz0.hpp"
#include "compat/native_heap.hpp"
#include "compat/native_layout.hpp"
#include "native_font_fixture.hpp"
#include <Game/System/LayoutHolder.hpp>
#include <Game/System/GameSystemFontHolder.hpp>
#include <Game/System/MessageHolder.hpp>
#include <Game/System/Language.hpp>
#include <Game/NPC/TalkMessageInfo.hpp>
#include <Game/Screen/CustomTagProcessor.hpp>
#include <Game/Screen/LayoutCoreUtil.hpp>
#include <Game/Util/MessageUtil.hpp>
#include <Game/Util/StringUtil.hpp>
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <JSystem/JKernel/JKRMemArchive.hpp>
#include <JSystem/JUtility/JUTException.hpp>
#include <nw4r/lyt/layout.h>
#include <nw4r/lyt/pane.h>
#include <nw4r/lyt/textBox.h>
#include <nw4r/lyt/window.h>
#include <nw4r/lyt/drawInfo.h>
#include <nw4r/ut/TextWriterBase.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#undef gx
class GameSystemObjHolder;
class JAISoundHandle;
void JUTException::panic_f(const char*, int, const char*, ...) { std::abort(); }
namespace {
GameSystemFontHolder* fonts = nullptr;
JKRMemArchive* font_archive = nullptr;
nw4r::ut::Font* fallback_font = nullptr;
[[noreturn]] void outside_fixture() { throw std::runtime_error("unrequested game bootstrap/audio/race path"); }
}
namespace MR {
nw4r::ut::Font* getFontOnCurrentLanguage() { return fonts ? fonts->mMessageFont : fallback_font; }
nw4r::ut::Font* getMenuFontNW4R() { return fonts ? fonts->mMenuFont : fallback_font; }
nw4r::ut::Font* getNumberFontNW4R() { return fonts ? fonts->mNumberFont : fallback_font; }
nw4r::ut::Font* getPictureFontNW4R() { return fonts ? fonts->mPictureFont : fallback_font; }
nw4r::ut::Font* getCinemaFontNW4R() { return fonts ? fonts->mCinemaFont : fallback_font; }
u32 getLanguage() { return LANGUAGE_USENGLISH; }
bool isPlayerLuigi() { return false; }
JAISoundHandle* startSystemSE(const char*, s32, s32) { outside_fixture(); }
GameSystemObjHolder* getGameSystemObjHolder() { outside_fixture(); }
u32 getRaceBestTime(int) { outside_fixture(); }
u32 getRaceCurrentTime() { outside_fixture(); }
JKRMemArchive* receiveArchive(const char* path) {
    if (std::strcmp(path, "/LayoutData/Font.arc") || !font_archive) outside_fixture();
    return font_archive;
}
void getMountedArchiveAndHeap(const char*, JKRArchive**, JKRHeap**) { outside_fixture(); }
void* decompressFileFromArchive(JKRArchive*, const char*, JKRHeap*, int, u32*) { outside_fixture(); }
}
namespace {
using Buffer = std::vector<u8>;
using namespace nw4r::lyt;
using font_fixture::put16;
using font_fixture::put32;
using font_fixture::block;
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void near(float value, float expected, const char* message) { require(std::fabs(value-expected)<.002f, message); }
Buffer read(const std::string& path) {
    std::ifstream file(path, std::ios::binary); if (!file) throw std::runtime_error("missing corpus " + path);
    return Buffer(std::istreambuf_iterator<char>(file), {});
}
void real(Buffer& bytes, std::size_t at, float value) { u32 bits; std::memcpy(&bits, &value, 4); put32(bytes, at, bits); }
struct Allocator {
    MEMAllocator api;
    JKRHeap* heap;
    std::size_t calls = 0, fail_at = SIZE_MAX, live = 0;
    static void* allocate(MEMAllocator* api, u32 size) {
        auto& self=*static_cast<Allocator*>(api->pHeap);
        if (self.calls++ == self.fail_at) return nullptr;
        auto* result=self.heap->alloc(size, alignof(std::max_align_t)); if(result) ++self.live; return result;
    }
    static void release(MEMAllocator* api, void* p) {
        auto& self=*static_cast<Allocator*>(api->pHeap); require(self.live != 0, "wrong allocator used for release");
        --self.live; self.heap->free(p);
    }
    explicit Allocator(JKRHeap* h): api{&functions,this,0,0},heap(h) {}
    static const MEMAllocatorFunc functions;
};
const MEMAllocatorFunc Allocator::functions{Allocator::allocate, Allocator::release};
struct Accessor : ResourceAccessor {
    std::map<std::string,Buffer> entries;
    void* GetResource(u32, const char* name, u32* size) override {
        auto it=entries.find(name); if(size) *size=it==entries.end()?0:it->second.size();
        return it==entries.end()?nullptr:it->second.data();
    }
    nw4r::ut::Font* GetFont(const char*) override { return fallback_font; }
};
Buffer minimal() {
    Buffer b(140); block(b,0,"RLYT",0xfeff000a);put32(b,8,b.size());put16(b,12,16);put16(b,14,3);
    block(b,16,"lyt1",20); b[24]=1;real(b,28,608);real(b,32,456);
    block(b,36,"pan1",76);b[44]=1;b[45]=4;b[46]=255;std::memcpy(b.data()+48,"RootPane",8);
    real(b,96,1);real(b,100,1);real(b,104,608);real(b,108,456);
    block(b,112,"grp1",28);std::memcpy(b.data()+120,"RootGroup",9);return b;
}
Buffer window_fixture(u8 frames) {
    const std::size_t window_size=124+std::size_t(frames)*8;
    Buffer b(16+20+80+window_size+28);
    block(b,0,"RLYT",0xfeff000a);put32(b,8,b.size());put16(b,12,16);put16(b,14,4);
    block(b,16,"lyt1",20);b[24]=1;real(b,28,608);real(b,32,456);
    block(b,36,"mat1",80);put16(b,44,1);put32(b,48,16);std::memcpy(b.data()+52,"WindowMaterial",14);
    const std::size_t at=116;
    block(b,at,"wnd1",window_size);b[at+8]=1;b[at+9]=4;b[at+10]=255;std::memcpy(b.data()+at+12,"RootWindow",10);
    real(b,at+60,1);real(b,at+64,1);real(b,at+68,608);real(b,at+72,456);
    for(unsigned i=0;i<4;++i){real(b,at+76+4*i,float(i+1));put32(b,at+104+4*i,0x203040ffu+i*0x10100000u);}
    b[at+92]=frames;put32(b,at+96,104);
    if(frames){put32(b,at+100,124);for(unsigned i=0;i<frames;++i){put32(b,at+124+4*i,124+4*frames+4*i);b[at+124+4*frames+4*i+2]=i%6;}}
    block(b,at+window_size,"grp1",28);std::memcpy(b.data()+at+window_size+8,"RootGroup",9);return b;
}
void windows(JKRExpHeap* heap) {
    Allocator allocator(heap);Accessor accessor;Layout::mspAllocator=&allocator.api;const auto before=heap->getTotalFreeSize();
    for(u8 frames:{0,1,4,8}){
        auto bytes=window_fixture(frames);auto original=bytes;bool success=false;
        for(std::size_t fail=0;fail<24;++fail){
            allocator.calls=0;allocator.fail_at=fail;
            {Layout layout;const auto ok=layout.Build(bytes.data(),bytes.size(),&accessor);
             if(ok){auto* window=dynamic_cast<Window*>(layout.mpRootPane);require(window&&window->mFrameNum==frames,"actual Window construction");
                near(window->mContentInflation.l,1,"window inflation l");near(window->mContentInflation.b,4,"window inflation b");
                require(window->mContent.vtxColors[0]==0x203040ffu&&window->mpMaterial,"content colors and material");
                for(unsigned i=0;i<frames;++i)require(window->mFrames[i].textureFlip==i%6&&window->mFrames[i].pMaterial,"all frame materials and flips");success=true;
             }else require(!layout.mpRootPane&&!layout.mpGroupContainer,"window allocation rollback publishes nothing");}
            require(allocator.live==0&&heap->getTotalFreeSize()==before,"window material/frame allocation rollback");if(success)break;
        }
        require(success&&bytes==original,"window completes and canonical bytes remain immutable");
        allocator.fail_at=SIZE_MAX;
        for(auto field:{std::size_t(92),std::size_t(96),std::size_t(120)}){
            auto bad=bytes;if(field==92)bad[116+field]=3;else if(field==96)put32(bad,116+field,0);else put16(bad,116+field,99);
            Layout layout;require(!layout.Build(bad.data(),bad.size(),&accessor),"malformed window frame/content metadata rejects");
        }
        if(frames){auto bad=bytes;bad[116+124+4*frames+2]=6;Layout layout;require(!layout.Build(bad.data(),bad.size(),&accessor),"unsupported texture flip rejects");}
        require(allocator.live==0&&heap->getTotalFreeSize()==before,"malformed window rollback");
    }
    Layout::mspAllocator=nullptr;
}
struct Sink : galaxy::gx::CommandSink {
    std::vector<std::shared_ptr<const galaxy::gx::DrawPacket>> packets;
    std::string error;
    bool draw(const galaxy::gx::State& state,const galaxy::gx::Draw& draw,galaxy::gx::MemoryReader& memory) override {
        auto capture=galaxy::gx::capture_draw(state,draw,memory);
        if(!capture){error=capture.status.message;return false;}
        auto plan=galaxy::gx::plan_gles_draw(*capture.packet);
        if(!plan){error=plan.status.message;return false;}
        packets.push_back(capture.packet);return true;
    }
    bool bp_write(const galaxy::gx::State&,u8,u32) override {return true;}
    bool invalidate_vertices() override {return true;}
};
void finish(galaxy::gx::NativeGx& context,const Sink& sink) {
    if(!context.finish()) throw std::runtime_error("actual layout GX capture: "+sink.error+" / "+context.decoder_status().message);
}
void synthetic(JKRExpHeap* heap) {
    Allocator owner(heap),other(heap);Accessor accessor;auto bytes=minimal();const auto before=heap->getTotalFreeSize();
    for(std::size_t fail=0;fail<3;++fail) {
        owner.calls=0;owner.fail_at=fail;Layout::mspAllocator=&owner.api;
        {Layout layout;bool ok=layout.Build(bytes.data(),bytes.size(),&accessor);
         if(fail<2) require(!ok&&!layout.mpRootPane&&!layout.mpGroupContainer,"failed layout must publish nothing");
         else require(ok&&layout.mpRootPane&&layout.mpGroupContainer,"minimal real layout build");
         Layout::mspAllocator=&other.api;}
        require(owner.live==0&&other.live==0&&heap->getTotalFreeSize()==before,"construction rollback and retained allocator");
    }
    owner.fail_at=SIZE_MAX;Layout::mspAllocator=&owner.api;
    for(std::size_t n=0;n<bytes.size();++n){Layout l;require(!l.Build(bytes.data(),n,&accessor)&&!l.mpRootPane,"truncated layout accepted");}
    for(auto at:{std::size_t(3),std::size_t(7),std::size_t(23),std::size_t(45)}) {
        auto bad=bytes;bad[at]=0xff;Layout l;require(!l.Build(bad.data(),bad.size(),&accessor),"malformed layout accepted");
    }
    {auto bad=bytes;std::memcpy(bad.data()+36,"wnd1",4);Layout l;require(!l.Build(bad.data(),bad.size(),&accessor),"unsupported window silently accepted");}
    {Layout l;require(l.Build(bytes.data(),bytes.size(),&accessor),"minimal build");auto* root=l.mpRootPane;
     require(!l.Build(bytes.data(),bytes.size(),&accessor)&&l.mpRootPane==root,"rebuild cannot replace live tree");}
    require(owner.live==0&&heap->getTotalFreeSize()==before,"minimal heap restored");
    Layout::mspAllocator=nullptr;
}
void text_span(JKRExpHeap* heap) {
    auto bytes=font_fixture::fixture();nw4r::ut::ResFont font;require(font.SetResource(bytes.data(),bytes.size()),"test font");fallback_font=&font;
    Allocator allocator(heap);Layout::mspAllocator=&allocator.api;
    Sink sink;galaxy::gx::NativeGx context(sink);galaxy::gx::NativeGxBinding binding(context);
    galaxy::assets::BrfntView parsed({bytes.data(),bytes.size()});auto source=context.register_source(parsed.glyphs.sheets.data(),parsed.glyphs.sheets.size(),galaxy::gx::SourceEncoding::canonical_big_endian);
    require(bool(source),"test font registration");charwriter_fixture::inherited_state();
    nw4r::ut::TextWriterBase<PetariChar16> writer;writer.SetFont(font);writer.SetupGX();writer.SetCursor(100,100);
    PetariChar16 single=u'A';near(writer.CalcStringWidth(&single,1),font.GetCharWidth('A'),"exact one-unit measurement");
    auto old=sink.packets.size();near(writer.Print(&single,0),0,"zero-length print");near(writer.CalcStringWidth(&single,0),0,"zero-length measurement");
    require(sink.packets.size()==old,"zero length emitted glyph");writer.Print(&single,1);finish(context,sink);require(sink.packets.size()==old+1,"actual exact one-unit PrintImpl");
    const PetariChar16 newline=u'\n';writer.Print(&newline,1);writer.CalcStringWidth(&newline,1);
    const PetariChar16 wrapped[]={u'A',u'B'};
    writer.SetWidthLimit(font.GetCharWidth('A'));writer.SetCursor(100,100);
    const PetariChar16* position=wrapped;nw4r::ut::Rect line;
    require(writer.CalcLineRectImpl(&line,&position,2)&&position==wrapped+1,"wrap must rewind final requested glyph");
    position=wrapped+1;require(!writer.CalcLineRectImpl(&line,&position,1)&&position==wrapped+2,"exact final line stream position");
    old=sink.packets.size();writer.SetCursor(100,100);writer.Print(wrapped,2);finish(context,sink);
    require(sink.packets.size()==old+2,"last-character wrap lost or duplicated glyph");
    near(writer.GetCursorX(),100+font.GetCharWidth('B'),"wrapped cursor X");near(writer.GetCursorY(),100+writer.GetLineHeight(),"wrapped cursor Y");
    writer.SetWidthLimit(nw4r::math::F_MAX);
    const PetariChar16 lines[]={u'A',u'\t',u'B',u'\n',u'A'};
    for(auto horizontal:{0u,1u,2u})for(auto vertical:{0u,0x100u,0x200u,0x300u}) {
        writer.SetDrawFlag(horizontal|vertical);writer.SetCursor(100,100);
        writer.CalcStringWidth(lines,5);old=sink.packets.size();writer.Print(lines,5);finish(context,sink);
        require(sink.packets.size()==old+3&&std::isfinite(writer.GetCursorX()),"aligned tab/newline draw");
        if(vertical==0x100u||vertical==0x200u)near(writer.GetCursorY(),100,"vertical cursor restoration");
        position=&single;writer.CalcLineRectImpl(&line,&position,0);require(position==&single,"empty measurement advanced stream");
    }
    writer.SetDrawFlag(0);
    Accessor accessor;auto layout_bytes=minimal();galaxy::compat::NativeLayoutData data(layout_bytes.data(),layout_bytes.size(),accessor);
    data.definition.fonts.push_back("test.brfnt");data.definition.materials.emplace_back();
    auto definition=galaxy::assets::LayoutPane{};definition.name="TxtTest";definition.scale={1,1};definition.size={100,30};
    definition.font=0;definition.material=0;definition.text_buffer_bytes=32;definition.font_size={3,4};
    TextBox textbox(definition,data,accessor);
    CustomTagProcessor processor(&textbox);writer.SetTagProcessor(&processor);
    const PetariChar16 picture[]={0x1a,0x0603,0};
    old=sink.packets.size();require(writer.CalcStringWidth(picture,3)>0,"actual picture-tag measurement");writer.Print(picture,3);finish(context,sink);
    require(sink.packets.size()==old+1,"actual picture-tag PrintImpl recursion");
    const PetariChar16 end_tag[]={0x1a,0x0601,1};
    old=sink.packets.size();writer.Print(end_tag,3);writer.CalcStringWidth(end_tag,3);finish(context,sink);
    require(sink.packets.size()==old,"end-draw tag emitted glyph");
    const PetariChar16 argument[]={0x1a,0x0e07,0,0,0,0,0,0};
    textbox.SetString(argument,0,7);processor.setArgString(u"AB",0);
    auto* argument_tag=textbox.mTextBuf+1;require(processor.mArgumentBindings.find(argument_tag),"argument binding");
    writer.CalcStringWidth(textbox.mTextBuf,textbox.mTextLen);writer.Print(textbox.mTextBuf,textbox.mTextLen);finish(context,sink);
    require(processor.mArgumentBindings.find(argument_tag),"measurement/draw reset discarded argument binding");
    writer.SetTagProcessor(nullptr);fallback_font=nullptr;Layout::mspAllocator=nullptr;
}
struct Mounted {
    galaxy::assets::Bytes bytes;
    JKRMemArchive archive;
    explicit Mounted(const std::string& path) : bytes([&]{auto raw=read(path);galaxy::assets::Bytes source(std::move(raw));return galaxy::assets::is_yaz0(source)?galaxy::assets::decompress_yaz0(source,64*1024*1024):source;}()) {
        require(archive.mountFixed(const_cast<u8*>(bytes.data()),bytes.size(),JKR_MEM_BREAK_FLAG_0),"actual bounded archive mount");
    }
};
struct Fonts {
    Mounted source;GameSystemFontHolder holder;
    explicit Fonts(const std::string& path):source(path) {font_archive=&source.archive;holder.createFontFromFile();fonts=&holder;}
    ~Fonts(){fonts=nullptr;font_archive=nullptr;delete holder.mMessageFont;delete holder.mPictureFont;delete holder.mMenuFont;delete holder.mNumberFont;delete holder.mCinemaFont;}
};
Pane* pane(Layout& l,const char* name){auto* p=l.mpRootPane->FindPaneByName(name,true);require(p,"original named pane missing");return p;}
AnimTransform* animate(Layout& layout,LayoutHolder& holder,const char* name,float frame){
    u32 size=0;auto* data=holder.GetResource('anim',name,&size);require(data&&size,"bounded original animation lookup");
    auto* animation=layout.CreateAnimTransform(data,size,&holder);require(animation,"original animation attach");
    layout.BindAnimation(animation);animation->mFrame=frame;layout.Animate(0);return animation;
}
void localized(Layout& layout,MessageData& messages,Fonts& font_data) {
    Sink sink;galaxy::gx::NativeGx context(sink);galaxy::gx::NativeGxBinding binding(context);
    std::vector<galaxy::gx::NativeSource> sources;
    for(const char* name:{"MessageFont26.brfnt","PictureFont.brfnt"}) {
        auto* bytes=font_data.source.archive.getResource(name);auto size=font_data.source.archive.getResSize(bytes);
        require(bytes&&size>0,"actual bounded text font");galaxy::assets::BrfntView font({bytes,std::size_t(size)});
        sources.push_back(context.register_source(font.glyphs.sheets.data(),font.glyphs.sheets.size(),galaxy::gx::SourceEncoding::canonical_big_endian));
        require(bool(sources.back()),"original font sheet registration");
    }
    charwriter_fixture::inherited_state();DrawInfo draw;draw.mViewRect=nw4r::ut::Rect(0,0,608,456);layout.CalculateMtx(draw);
    char id[128];MR::getLayoutMessageID(id,"PressStart","PressAB");require(!std::strcmp(id,"Layout_PressStartPressAB"),"actual layout message ID");
    TalkMessageInfo info;require(messages.getMessageDirect(&info,id),"original localized PressAB message");auto* text=reinterpret_cast<const PetariChar16*>(info._0);
    unsigned pictures=0;for(auto* p=text;*p;){if(*p==0x1a){MessageEditorMessageTag tag(p+1);pictures+=tag.getGroup()==3;p+=tag.getSkipLength()+1;}else++p;}
    require(pictures==2,"original PressAB must contain A/B picture tags");
    for(const char* name:{"TxtStart","ShaStart"}){
        auto* box=dynamic_cast<TextBox*>(pane(layout,name));require(box,"original PressStart TextBox");
        LayoutCoreUtil::reallocateTextBoxMessage(box,MR::getStringLengthWithMessageTag(text));
        require(LayoutCoreUtil::setTextBoxMessage(box,text)>0,"actual replacement and TextBox copy");
        CustomTagProcessor processor(box);processor.mIsShadow=name[0]=='S';box->SetTagProcessor(&processor);
        auto rect=box->GetTextDrawRect();require(rect.GetWidth()>100&&std::isfinite(rect.GetWidth()),"localized tag/font measurement");
        const auto before=sink.packets.size();box->DrawSelf(draw);finish(context,sink);
        require(sink.packets.size()>before+2,"actual localized TextBox PrintImpl glyph capture");
        box->SetTagProcessor(nullptr);
    }
}
void corpus(JKRExpHeap* heap,const std::string& root,const char* embedded = nullptr) {
    Fonts font_data(root+"/LayoutData/Font.arc");Mounted message_archive(root+"/UsEnglish/MessageData/Message.arc");
    auto* bmg=message_archive.archive.getResource("Message.bmg");auto* ids=message_archive.archive.getResource("MessageId.tbl");
    require(bmg&&ids,"original message members");MessageData messages(bmg,message_archive.archive.getResSize(bmg),ids,message_archive.archive.getResSize(ids));
    for(const char* name:{"TitleLogo","PressStart","FileSelect","PauseMenu"}) {
        Mounted archive(root+"/LayoutData/"+name+".arc");LayoutHolder holder(archive.archive);Allocator allocator(heap);Layout::mspAllocator=&allocator.api;
        u32 size=0;auto filename=std::string(name)+".brlyt";auto* bytes=holder.GetResource('blyt',filename.c_str(),&size);
        require(bytes&&size,"actual LayoutHolder bounded delivery");Buffer original(static_cast<u8*>(bytes),static_cast<u8*>(bytes)+size);
        const auto free_before=heap->getTotalFreeSize();
        {
            Layout layout;require(layout.Build(bytes,size,&holder),"original layout build");near(layout.mLayoutSize.width,608,"original width");near(layout.mLayoutSize.height,456,"original height");
            auto definition=galaxy::assets::Brlyt({bytes,size});require(layout.GetTextureSources().size()==definition.textures.size(),"unique original TPL source spans");
            for(const auto& p:definition.panes){auto* actual=pane(layout,p.name.c_str());near(actual->mSize.width,p.size[0],"native pane width");require(actual->mAlpha==p.alpha,"native pane alpha");}
            for(u32 i=0;i<holder.mAnimRes.mCount;++i){auto* info=holder.mAnimRes.getFileInfo(i);auto* a=animate(layout,holder,info->mName,0);layout.UnbindAnimation(a);}
            if(!std::strcmp(name,"TitleLogo")){
                auto* a=animate(layout,holder,"Appear.brlan",2);auto* logo=pane(layout,"SMGTitleLogo");near(logo->mTranslate.y,-15,"original Hermite translation frame2");near(logo->mScale.x,.5f,"original scale frame2");
                a->mFrame=4;layout.Animate(0);near(logo->mTranslate.y,0,"duplicate frame endpoint");near(logo->mScale.y,1,"duplicate scale endpoint");layout.UnbindAnimation(a);
                a=animate(layout,holder,"Wait.brlan",10000);near(pane(layout,"PicLogoGalaxy")->GetMaterial()->GetTexSRTAry()[0].translate.x,.961764693f,"original texture SRT endpoint");layout.UnbindAnimation(a);
                a=animate(layout,holder,"ReactionA.brlan",80);require(pane(layout,"PicBloomA")->GetMaterial()->GetTevColor(1).a==120,"original signed TEV animation");layout.UnbindAnimation(a);
            }else if(!std::strcmp(name,"PressStart")){
                localized(layout,messages,font_data);auto* a=animate(layout,holder,"Appear.brlan",30);require(pane(layout,"PressAB")->mAlpha==255,"PressStart alpha endpoint");layout.UnbindAnimation(a);
            }
        }
        require(allocator.live==0&&heap->getTotalFreeSize()==free_before&&heap->check(),"original layout/animation heap restored");
        require(std::equal(original.begin(),original.end(),static_cast<u8*>(bytes)),"original layout bytes mutated");
        Layout::mspAllocator=nullptr;std::cout<<"original "<<name<<" build/animation/teardown passed\n";
    }
    {
        Mounted archive(root+"/UsEnglish/LayoutData/WiiRemoteStrapReplace.arc");LayoutHolder holder(archive.archive);
        Allocator allocator(heap);Layout::mspAllocator=&allocator.api;
        {
            u32 size=0;auto* bytes=holder.GetResource('blyt',"WiiRemoteStrapReplace.brlyt",&size);
            Layout layout;require(bytes&&size&&layout.Build(bytes,size,&holder),"original strap layout build");
            Sink sink;galaxy::gx::NativeGx context(sink);galaxy::gx::NativeGxBinding binding(context);
            charwriter_fixture::inherited_state();DrawInfo draw;draw.mViewRect=nw4r::ut::Rect(0,0,608,456);layout.CalculateMtx(draw);
            for(unsigned repeat=0;repeat<3;++repeat) {
                const auto before=sink.packets.size();layout.Draw(draw);finish(context,sink);
                require(sink.packets.size()>before,"original strap actual Layout::Draw emits owned packets");
                require(context.source_count()==0&&context.source_bytes()==0,"draw-scoped layout texture sources released");
            }
        }
        require(allocator.live==0,"strap allocator restored");Layout::mspAllocator=nullptr;
        std::cout<<"original strap automatic bounded TPL draw sources passed\n";
    }
    if(embedded){
        Mounted outer(std::string(embedded)+"/ErrorMessageArchive.arc");
        auto* packed=outer.archive.getResource("/LayoutData/ErrorMessageWindow.arc");auto packed_size=outer.archive.getResSize(packed);
        require(packed&&packed_size>0,"original embedded error-window archive");
        galaxy::assets::Bytes packed_view(Buffer(static_cast<u8*>(packed),static_cast<u8*>(packed)+packed_size));
        auto decoded=galaxy::assets::is_yaz0(packed_view)?galaxy::assets::decompress_yaz0(packed_view,8*1024*1024):packed_view;
        JKRMemArchive archive;require(archive.mountFixed(const_cast<u8*>(decoded.data()),decoded.size(),JKR_MEM_BREAK_FLAG_0),"embedded window mount");
        LayoutHolder holder(archive);Allocator allocator(heap);Layout::mspAllocator=&allocator.api;
        for(unsigned file=0;file<holder.mLayoutRes.mCount;++file){
            const auto* name=holder.mLayoutRes.getFileInfo(file)->mName;u32 size=0;auto* source=holder.GetResource('blyt',name,&size);
            require(source&&size,"original embedded layout");const auto definition=galaxy::assets::Brlyt({source,size});
            const auto before=heap->getTotalFreeSize();unsigned count=0;
            { Layout layout;require(layout.Build(source,size,&holder),"actual error-window layout build");
              for(const auto& pane_def:definition.panes)if(pane_def.kind==0x776e6431){auto* window=dynamic_cast<Window*>(pane(layout,pane_def.name.c_str()));
                  require(window&&window->mFrameNum==pane_def.frames.size(),"original window frame metadata");++count;}
              require(count>0,"original error layout includes actual windows");
              {
                  Sink sink;galaxy::gx::NativeGx context(sink);galaxy::gx::NativeGxBinding binding(context);
                  std::vector<galaxy::gx::NativeSource> sources;
                  for(const auto span:layout.GetTextureSources()){
                      sources.push_back(context.register_source(span.data(),span.size(),galaxy::gx::SourceEncoding::canonical_big_endian));
                      require(bool(sources.back()),"original window texture registration");
                  }
                  charwriter_fixture::inherited_state();DrawInfo draw;draw.mViewRect=nw4r::ut::Rect(0,0,608,456);layout.CalculateMtx(draw);
                  for(const auto& pane_def:definition.panes)if(pane_def.kind==0x776e6431)dynamic_cast<Window*>(pane(layout,pane_def.name.c_str()))->DrawSelf(draw);
                  finish(context,sink);require(sink.packets.size()>=count,"original Window drawing produces admitted GX packets");
              }
              for(u32 i=0;i<holder.mAnimRes.mCount;++i){auto* info=holder.mAnimRes.getFileInfo(i);auto* animation=animate(layout,holder,info->mName,0);layout.UnbindAnimation(animation);}
            }
            require(allocator.live==0&&heap->getTotalFreeSize()==before,"original embedded window/animation heap restored");
            std::cout<<"original embedded "<<name<<" windows="<<count<<" build/animation/teardown passed\n";
        }
        Layout::mspAllocator=nullptr;
    }
}
}
int main(int argc,char** argv){try{
    alignas(64) static std::array<u8,128*1024*1024> arena;
    require(galaxy::compat::configure_heap_arena(arena.data(),arena.size()),"heap arena");auto* heap=JKRExpHeap::createRoot(arena.size(),false);require(heap,"root heap");
    JKRFileLoader::initializeVolumeList();synthetic(heap);windows(heap);text_span(heap);if(argc==2||argc==3)corpus(heap,argv[1],argc==3?argv[2]:nullptr);else require(argc==1,"usage: layout test [original extracted files root [embedded root]]");
    heap->destroy();std::cout<<"native layout tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
