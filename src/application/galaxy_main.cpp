#include "application/native_boot.hpp"
#include "compat/native_heap.hpp"
#include "graphics/gles_renderer.hpp"
#include "graphics/native_gx_sdk.hpp"
#include "platform/native_ai.hpp"
#include "platform/native_input.hpp"
#include "platform/native_lifecycle.hpp"
#include "platform/native_video.hpp"
#include "platform/sdl_audio_output.hpp"
#include "platform/sdl_input.hpp"
#include <GLES3/gl31.h>
#include <SDL.h>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <unistd.h>
#undef gx

void petari_main();

namespace {
using namespace galaxy;

class DrawSink final : public gx::CommandSink {
public:
    explicit DrawSink(gx::GlesRenderer& renderer) : renderer_(renderer) {}
    bool draw(const gx::State& state, const gx::Draw& draw, gx::MemoryReader& memory) override {
        compat::HostAllocationScope host;
        renderer_.draw_direct(state, draw, memory, gx::TextureCmprModel::gx_candidate_v1);
        return true;
    }
    // Draw-done, token and copy-execute writes only get here from raw display
    // lists. Their effects are implemented behind the SDK calls alone.
    bool bp_write(const gx::State&, std::uint8_t address, std::uint32_t) override {
        return address != 0x45 && address != 0x47 && address != 0x48 && address != 0x52;
    }
    bool invalidate_vertices() override { return true; }
private:
    gx::GlesRenderer& renderer_;
};

// Retraces run on the game thread; presentation is queued behind the frame's GX
// work on the decode thread, and the renderer's submission thread swaps.
class Video final : public platform::VideoBackend {
public:
    Video(SDL_Window* window, gx::GlesRenderer& renderer) : window_(window), renderer_(renderer) {}
    void attach(gx::NativeGx& context) { context_ = &context; }
    void retrace(const platform::VideoOutput& output) override {
        compat::HostAllocationScope host;
        // SDL reports SIGINT/SIGTERM as SDL_QUIT; leave like the HOME menu's exit does.
        SDL_Event event;
        while (SDL_PollEvent(&event))
            if (event.type == SDL_QUIT) throw platform::ApplicationExit(platform::ExitReason::frontend);
        if (!context_) throw std::logic_error("retrace before the GX worker started");
        context_->post([this, output] {
            compat::HostAllocationScope host;
            int width = 0, height = 0;
            SDL_GL_GetDrawableSize(window_, &width, &height);
            const bool black = !output.configured || output.black;
            gx::FramebufferView frame;
            if (!black) frame = context_->framebuffer(output.framebuffer);
            renderer_.present_framebuffer(frame, width, height, black);
        });
    }
private:
    SDL_Window* window_;
    gx::GlesRenderer& renderer_;
    gx::NativeGx* context_ = nullptr;
};

struct Display {
    SDL_Window* window = nullptr;
    SDL_GLContext gl = nullptr;
    Display() {
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER))
            throw std::runtime_error(SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
        window = SDL_CreateWindow("Super Mario Galaxy", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 640, 480,
                                  SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN);
        if (window) gl = SDL_GL_CreateContext(window);
        if (!gl) {
            const std::string error = SDL_GetError();
            release();
            throw std::runtime_error(error);
        }
    }
    ~Display() { release(); }
    Display(const Display&) = delete;
    Display& operator=(const Display&) = delete;
private:
    void release() noexcept {
        if (gl) SDL_GL_DeleteContext(gl);
        if (window) SDL_DestroyWindow(window);
        gl = nullptr;
        window = nullptr;
        SDL_Quit();
    }
};

// PortMaster's device_info.txt exports the device's stick count; other launches get two.
unsigned analog_sticks() {
    const char* value = std::getenv("ANALOG_STICKS");
    return value && value[0] >= '0' && value[0] <= '2' && value[1] == 0 ? unsigned(value[0] - '0') : 2;
}

platform::ExitReason run(const char* disc, const char* embedded, const char* saves, const char* programs) {
    Display display;
    std::printf("GL renderer: %s, %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
    gx::GlesLimits limits;
    limits.direct.shading = gx::DirectShading::fast;
    limits.direct.program_cache = programs;
    gx::GlesRenderer renderer(limits);
    platform::SdlAudioOutput audio;
    platform::NativeAiBinding audio_binding(audio);
    platform::SdlInput input(-1, analog_sticks());
    platform::NativeInputBinding input_binding(input);
    DrawSink sink(renderer);
    Video video(display.window, renderer);
    application::NativeBoot boot(disc, embedded, video, saves);
    gx::NativeGx context(sink, {}, &renderer, &renderer, &renderer, &renderer, &renderer);
    gx::NativeGxBinding binding(context);
    context.set_bloom_backend(&renderer);
    compat::HeapAllocationScope allocation(nullptr);
    {
        compat::HostAllocationScope host;
        SDL_GL_MakeCurrent(display.window, nullptr);
        renderer.set_swap([&display] { SDL_GL_SwapWindow(display.window); });
        context.start_worker(
            [&] {
                renderer.adopt_thread();
                renderer.start_submission([] {}, [&display] { SDL_GL_MakeCurrent(display.window, display.gl); },
                                          [&display] { SDL_GL_MakeCurrent(display.window, nullptr); });
            },
            [&renderer] { renderer.stop_submission(); });
    }
    // The renderer must own the context again before it is destroyed.
    struct Worker {
        gx::NativeGx& context;
        gx::GlesRenderer& renderer;
        const Display& display;
        ~Worker() {
            try { context.stop_worker(); } catch (...) {}
            SDL_GL_MakeCurrent(display.window, display.gl);
            renderer.adopt_thread();
        }
    } worker{context, renderer, display};
    video.attach(context);
    try {
        petari_main();
    } catch (const platform::ApplicationExit& exit) {
        return exit.reason;
    }
    throw std::logic_error("the game returned without an exit request");
}
}

int main(int argc, char** argv) {
    if (argc != 5) {
        std::fprintf(stderr, "usage: %s GAMEDATA EMBEDDED SAVES SHADER_CACHE\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    int status = 0;
    try {
        if (run(argv[1], argv[2], argv[3], argv[4]) == platform::ExitReason::restart) {
            execv("/proc/self/exe", argv);
            std::perror("restart");
            status = 1;
        }
    } catch (const std::exception& error) {
        std::fprintf(stderr, "galaxy: %s\n", error.what());
        status = 1;
    }
    // Petari's static objects still point into the released game arenas. The
    // console never destroys them, so neither does this process.
    std::fflush(nullptr);
    std::_Exit(status);
}
