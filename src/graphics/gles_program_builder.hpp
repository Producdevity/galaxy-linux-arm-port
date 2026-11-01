#pragma once

#include "graphics/gles_program_cache.hpp"
#include "graphics/gx_draw.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace galaxy::gx {

struct GlesProgramBuilderStats {
    std::size_t listed = 0, cached = 0, built = 0, rejected = 0, failed = 0, requested = 0;
    bool listed_done = false;
};

// Builds programs into a program cache on one low-priority thread with its own EGL
// context sharing the current one: first the fast programs of program lists (see
// ProgramList), then whatever the renderer requests, ahead of the rest of the lists.
// Draws then load binaries instead of compiling. Construct with the renderer's
// context current; without EGL or a shareable context, running() is false.
class GlesProgramBuilder {
public:
    GlesProgramBuilder(GlesProgramCache&, std::vector<std::string> lists, FramebufferFetch);
    // Stops after the program in progress.
    ~GlesProgramBuilder();
    GlesProgramBuilder(const GlesProgramBuilder&) = delete;
    GlesProgramBuilder& operator=(const GlesProgramBuilder&) = delete;
    bool running() const { return thread_.joinable() && !stop_; }
    void request(const std::string& vertex, const std::string& fragment);
    // Requested and neither stored nor failed yet.
    bool building(const std::string& vertex, const std::string& fragment) const;
    GlesProgramBuilderStats stats() const;

private:
    struct Context;
    void run();
    bool serve_request();
    void build(const std::string& vertex, const std::string& fragment, std::atomic<std::size_t>& count);
    GlesProgramCache& cache_;
    std::vector<std::string> lists_;
    FramebufferFetch fetch_;
    std::unique_ptr<Context> context_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::pair<std::string, std::string>> requests_;
    std::unordered_set<std::uint64_t> building_;
    std::atomic<bool> stop_{false}, listed_done_{false};
    std::atomic<std::size_t> listed_{0}, cached_{0}, built_{0}, rejected_{0}, failed_{0}, requested_{0};
    std::thread thread_;
};

} // namespace galaxy::gx
