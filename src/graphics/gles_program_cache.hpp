#pragma once

#include <atomic>
#include <cstdint>
#include <string>

namespace galaxy::gx {

struct GlesProgramCacheStats {
    std::uint64_t hits = 0, misses = 0, rejected = 0, stored = 0, store_failures = 0;
};

// Linked program binaries kept across runs in one directory, keyed by the GL
// driver's identity and the exact shader sources. GL thread only, except stats().
class GlesProgramCache {
public:
    // An empty directory, a missing parent directory or a driver without program
    // binary formats disables the cache: every load misses and nothing is stored.
    explicit GlesProgramCache(std::string directory);
    GlesProgramCache(const GlesProgramCache&) = delete;
    GlesProgramCache& operator=(const GlesProgramCache&) = delete;
    bool enabled() const { return enabled_; }
    // A linked program for these sources, or 0. Entries the driver no longer
    // accepts are deleted.
    unsigned load(const std::string& vertex, const std::string& fragment);
    // Before glLinkProgram, so the driver keeps the binary retrievable.
    void prepare(unsigned program) const;
    void store(unsigned program, const std::string& vertex, const std::string& fragment);
    GlesProgramCacheStats stats() const;

private:
    std::string path(const std::string& vertex, const std::string& fragment) const;
    std::string directory_, identity_;
    bool enabled_ = false;
    std::atomic<std::uint64_t> hits_{0}, misses_{0}, rejected_{0}, stored_{0}, store_failures_{0};
};

} // namespace galaxy::gx
