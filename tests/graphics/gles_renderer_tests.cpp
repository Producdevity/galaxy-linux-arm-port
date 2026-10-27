#include "graphics/gles_renderer.hpp"
#include "gx_draw_fixture.hpp"
#include <GLES3/gl31.h>
#include <iostream>
#include <thread>

namespace fake {
extern GLenum error, wait_result;
extern unsigned clears, uploads, draws, draw_first, sampler_seen, pack_seen, unpack_seen, pack_pbo_seen, unpack_pbo_seen;
extern std::size_t pack_required, unpack_required;
} // namespace fake
using namespace galaxy::gx;
using namespace galaxy::gx::test;
namespace {
template <class Function> void rejects(Function action, const char *message) {
    bool threw = false;
    try {
        action();
    } catch (const std::exception &) {
        threw = true;
    }
    check(threw, message);
}
void failed_upload_poison() {
    GlesRenderer renderer;
    Fixture fixture;
    auto original = fixture.capture();
    renderer.draw(packet(original));
    std::fill(fixture.memory.bytes.begin(), fixture.memory.bytes.end(), 0x42);
    auto changed = fixture.capture();
    fake::error = GL_INVALID_ENUM;
    rejects([&] { renderer.draw(packet(changed)); }, "draw must report GL error");
    const auto uploads = fake::uploads, draws = fake::draws;
    rejects([&] { renderer.draw(packet(original)); }, "a failed renderer cannot trust its old image cache");
    rejects([&] { renderer.clear({{0, 0, 0}}); }, "clear after GL failure");
    rejects([&] { renderer.present(640, 480); }, "present after GL failure");
    rejects([&] { renderer.readback(); }, "readback after GL failure");
    check(fake::uploads == uploads && fake::draws == draws, "poisoned renderer issues no further draw/upload");
    check(renderer.stats().draws == 1, "statistics remain readable after failure");
}
void inherited_transfer_state() {
    GlesRenderer renderer;
    Fixture fixture;
    auto captured = fixture.capture();
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 19);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 1);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 3);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
    GLuint buffers[2]{}, sampler = 0;
    glGenBuffers(2, buffers);
    glGenSamplers(1, &sampler);
    glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, buffers[0]);
    glBindSampler(3, sampler);
    renderer.draw(packet(captured));
    check(fake::unpack_seen == 0 && fake::unpack_pbo_seen == 0 && fake::sampler_seen == 0,
          "external row/PBO/sampler state cannot redirect texture upload or sampling");
    check(fake::unpack_required == captured.packet->textures[3]->levels()[0].rgba.size(), "upload fits owned bytes");
    glPixelStorei(GL_PACK_ROW_LENGTH, 700);
    glPixelStorei(GL_PACK_SKIP_ROWS, 1);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 8);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, buffers[1]);
    const auto pixels = renderer.readback();
    check(fake::pack_seen == 0 && fake::pack_pbo_seen == 0 && fake::pack_required == pixels.size(),
          "readback fits owned allocation regardless of inherited pixel-store state");
    glDeleteBuffers(2, buffers);
    glDeleteSamplers(1, &sampler);
}
void fence_failure_and_thread_owner() {
    GlesRenderer renderer;
    renderer.present(640, 480);
    fake::wait_result = GL_WAIT_FAILED;
    rejects([&] { renderer.present(640, 480); }, "failed retirement is not successful presentation");
    rejects([&] { renderer.present(640, 480); }, "failed retirement cannot accumulate more fences");
    fake::wait_result = GL_ALREADY_SIGNALED;
    GlesRenderer other;
    Fixture fixture;
    auto captured = fixture.capture();
    std::thread foreign(
        [&] { rejects([&] { other.draw(packet(captured)); }, "foreign thread cannot use GL context"); });
    foreign.join();
    other.draw(packet(captured));
    check(other.stats().draws == 1, "owner remains usable after foreign-thread rejection");
}
void resident_texture_cache() {
    GlesRenderer renderer;Fixture f;auto first=f.capture();renderer.draw(packet(first));
    std::fill(f.memory.bytes.begin(),f.memory.bytes.end(),0x42);auto second=f.capture();renderer.draw(packet(second));
    renderer.draw(packet(first));renderer.draw(packet(second));
    check(renderer.stats().texture_uploads==2,"alternating content stays resident");
    f.bp(0x83,1);auto repeat=f.capture();renderer.draw(packet(repeat));
    check(renderer.stats().texture_uploads==3,"sampler state is part of resident texture identity");
    renderer.draw(packet(second));check(renderer.stats().texture_uploads==3,"sampler variant does not overwrite earlier object");
    GlesLimits limits;limits.textures=1;limits.texture_bytes=128;
    GlesRenderer bounded(limits);bounded.draw(packet(first));bounded.draw(packet(second));bounded.draw(packet(first));
    check(bounded.stats().texture_uploads==3 && bounded.stats().texture_bytes==128,"resident eviction obeys entry and byte budgets");
}
void rgb8_replacement_boundary() {
    GlesRenderer renderer; EfbClear clear;clear.rectangle={0,0,640,456};clear.rgba6=true;
    clear.color_write=true;clear.alpha_write=true;renderer.clear_efb(clear);
    Fixture f;auto partial=f.capture();
    rejects([&]{renderer.draw(packet(partial));}, "partial RGB8 draw cannot reinterpret RGBA6");
    f.full_opaque_quad();auto full=f.capture();renderer.draw(packet(full));
    renderer.draw(packet(partial));
    check(renderer.stats().draws==2, "full opaque replacement switches format for subsequent RGB8 draws");
}
void clear_boundary() {
    GlesRenderer renderer; EfbClear clear; clear.rectangle={0,0,640,456};
    const auto count=fake::clears;renderer.clear_efb(clear);
    check(fake::clears==count+1,"native clear reaches GPU even when only depth is written");
    clear.rectangle={639,455,2,1};rejects([&]{renderer.clear_efb(clear);},"invalid clear extent rejected");
    clear.rectangle={0,0,640,456};renderer.clear_efb(clear);
    clear.rgba6=true;clear.alpha_write=true;clear.color_write=true;renderer.clear_efb(clear);
    clear.rectangle={1,1,2,2};clear.rgba6=false;
    rejects([&]{renderer.clear_efb(clear);},"partial clear cannot reinterpret EFB storage");
    clear.rectangle={0,0,640,456};renderer.clear_efb(clear);
    fake::error=GL_INVALID_OPERATION;
    rejects([&]{renderer.clear_efb(clear);},"clear propagates driver failure");
    rejects([&]{renderer.present(640,480);},"failed clear poisons renderer");
}
void display_copy_boundary() {
    GlesRenderer renderer;DisplayCopy copy;copy.width=16;copy.height=16;copy.stride=64;
    copy.filter={{0,64,0}};copy.clamp_top=true;copy.clamp_bottom=true;
    alignas(32)std::array<std::uint8_t,1024> bytes{};
    glPixelStorei(GL_PACK_SKIP_ROWS,5);glPixelStorei(GL_PACK_SKIP_PIXELS,9);glBindBuffer(GL_PIXEL_PACK_BUFFER,123);
    renderer.copy_display(copy,bytes.data(),bytes.size());
    check(fake::pack_seen==0&&fake::pack_pbo_seen==0&&fake::pack_required==15*64+32,"XFB GPU readback obeys explicit row stride and bounds");
    auto calls=fake::draws;rejects([&]{renderer.copy_display(copy,bytes.data(),16);},"short XFB target rejected");
    check(fake::draws==calls,"short copy target fails before GL draw");
    FramebufferView frame{{bytes.data(),bytes.size()},16,16,64};
    glPixelStorei(GL_UNPACK_SKIP_ROWS,7);glPixelStorei(GL_UNPACK_SKIP_PIXELS,3);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,456);glBindSampler(0,789);
    renderer.present_framebuffer(frame,640,480);
    check(fake::unpack_seen==0&&fake::unpack_pbo_seen==0&&fake::unpack_required==15*64+32,"VI upload honors actual XFB stride and resets inherited transfers");
    renderer.present_framebuffer({},640,480,true);
    check(renderer.stats().display_copies==1&&renderer.stats().presentations==2,"copy and VI counters separate");
    fake::error=GL_INVALID_OPERATION;rejects([&]{renderer.copy_display(copy,bytes.data(),bytes.size());},"copy driver error propagates");
    rejects([&]{renderer.present_framebuffer(frame,640,480);},"failed copy cannot present");
}
void validation_precedes_mutation() {
    GlesRenderer renderer;
    DrawPacket incomplete;
    rejects([&] { renderer.draw(incomplete); }, "incomplete packet rejected");
    Fixture fixture;
    auto captured = fixture.capture();
    renderer.draw(packet(captured));
    check(renderer.stats().draws == 1, "pure validation failure does not corrupt renderer state");
    rejects([&] { renderer.present(0, 480); }, "invalid drawable rejected");
    renderer.present(640, 480);
}
} // namespace
void explicit_completion() {
    GlesRenderer renderer;
    renderer.wait_until_idle();
    fake::wait_result = GL_CONDITION_SATISFIED;
    renderer.wait_until_idle();
    fake::wait_result = GL_TIMEOUT_EXPIRED;
    rejects([&] { renderer.wait_until_idle(); }, "timed out GPU completion rejects");
    rejects([&] { renderer.clear({{0,0,0}}); }, "failed completion latches renderer failure");
    fake::wait_result = GL_ALREADY_SIGNALED;
}
int main() {
    explicit_completion();
    try {
        resident_texture_cache();
        failed_upload_poison();
        inherited_transfer_state();
        fence_failure_and_thread_owner();
        validation_precedes_mutation();
        rgb8_replacement_boundary(); clear_boundary();
        display_copy_boundary();
        std::cout << "GLES dispatch boundary tests passed (not GPU rendering proof)\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
