#pragma once

#include "assets/bytes.hpp"
#include <optional>
#include <string>

namespace galaxy::assets {

struct DiscEntry {
    std::string name;
    std::uint32_t parent = 0;
    std::uint32_t next = 0;
    std::uint32_t length = 0;
    std::uint64_t byte_offset = 0;
    bool directory = false;
};

// Wii disc FST: original big-endian 12-byte records, with word-addressed file
// offsets. Entry numbers are stable and never replaced by native pointers.
class DiscTable {
public:
    explicit DiscTable(const Bytes& fst);
    std::size_t size() const noexcept { return entries_.size(); }
    const DiscEntry& entry(std::uint32_t index) const;
    // Pinned SDK ASCII case-insensitive lookup, including its root-reset '/'
    // behavior between components. Relative lookups require a directory cwd.
    std::optional<std::uint32_t> resolve(std::string_view path, std::uint32_t cwd = 0) const;
    std::string path(std::uint32_t index) const;
private:
    std::vector<DiscEntry> entries_;
};

} // namespace galaxy::assets
