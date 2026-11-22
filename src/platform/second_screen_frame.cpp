#include "platform/second_screen_frame.hpp"
#include <GLES3/gl3.h>

namespace galaxy::platform::second_screen {
void FrameCopy::capture(int source_width, int source_height) {
    if (source_width <= 0 || source_height <= 0) return;
    std::lock_guard<std::mutex> guard(lock_);
    int slot = 0;
    while (slot == ready_ || slot == pending_) ++slot;
    if (!textures_[slot]) {
        GLint bound = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
        glGenTextures(1, &textures_[slot]);
        glBindTexture(GL_TEXTURE_2D, textures_[slot]);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGB565, width, height);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, GLuint(bound));
        glGenFramebuffers(1, &framebuffers_[slot]);
        GLint draw = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffers_[slot]);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures_[slot], 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(draw));
    }
    GLint read = 0, draw = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffers_[slot]);
    glBlitFramebuffer(0, 0, source_width, source_height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(draw));
    if (scissor) glEnable(GL_SCISSOR_TEST);
    // A copy the screen never saw is dropped; its slot is free again.
    if (pending_fence_) glDeleteSync(static_cast<GLsync>(pending_fence_));
    pending_fence_ = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    pending_ = slot;
    aspects_[slot] = float(source_width) / float(source_height);
}

FrameCopy::Image FrameCopy::acquire() {
    std::lock_guard<std::mutex> guard(lock_);
    if (pending_fence_) {
        const GLenum state = glClientWaitSync(static_cast<GLsync>(pending_fence_), 0, 0);
        if (state == GL_ALREADY_SIGNALED || state == GL_CONDITION_SATISFIED) {
            glDeleteSync(static_cast<GLsync>(pending_fence_));
            pending_fence_ = nullptr;
            ready_ = pending_;
            pending_ = -1;
        }
    }
    if (ready_ < 0) return {};
    return {textures_[ready_], aspects_[ready_]};
}
}
