#include "graphics/gles_renderer.hpp"
#include "gx_draw_fixture.hpp"
#include <GLES3/gl31.h>
#include <iostream>
#include <thread>

namespace fake {
extern GLenum error, wait_result;
extern unsigned uploads, draws, draw_first, sampler_seen, pack_seen, unpack_seen, pack_pbo_seen, unpack_pbo_seen;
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
int main() {
    try {
        failed_upload_poison();
        inherited_transfer_state();
        fence_failure_and_thread_owner();
        validation_precedes_mutation();
        std::cout << "GLES dispatch boundary tests passed (not GPU rendering proof)\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
