#pragma once
#include "platform/native_video.hpp"
namespace starlet::gx {
class GlesRenderer;
}
struct SDL_Window;
namespace galaxy::platform {
class SdlVideoOutput final : public VideoBackend {
  public:
    SdlVideoOutput(SDL_Window *, starlet::gx::GlesRenderer &);
    // Needs the game thread's NativeGx binding and the current GL context.
    void retrace(const VideoOutput &) override;

  private:
    SDL_Window *window_;
    starlet::gx::GlesRenderer &renderer_;
};
} // namespace galaxy::platform
