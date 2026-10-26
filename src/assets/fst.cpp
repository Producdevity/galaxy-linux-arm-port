#include "assets/fst.hpp"

#include <algorithm>
#include <unordered_set>

namespace galaxy::assets {
namespace {
unsigned char lower(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a'-'A') : c; }
bool same(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
        [](unsigned char x, unsigned char y) { return lower(x) == lower(y); });
}
}

DiscTable::DiscTable(const Bytes& fst) {
    constexpr std::size_t max_bytes = 8 * 1024 * 1024, max_entries = 65536;
    if (fst.size() > max_bytes || fst.size() < 12 || fst.be32(0) != 0x01000000 || fst.be32(4) != 0)
        throw AssetError("invalid Wii FST root or byte limit");
    const auto count = fst.be32(8);
    if (!count || count > max_entries) throw AssetError("FST entry count exceeds limit");
    const auto strings = checked_multiply(count, 12);
    fst.check(0, strings);
    entries_.reserve(count);
    entries_.push_back({"", 0, count, 0, 0, true});
    std::vector<std::uint32_t> parents{0};
    std::unordered_set<std::string> names;
    for (std::uint32_t i = 1; i < count; ++i) {
        while (!parents.empty() && entries_[parents.back()].next == i) parents.pop_back();
        if (parents.empty() || parents.size() > 64) throw AssetError("invalid FST nesting");
        const auto at = std::size_t(i) * 12;
        const auto word = fst.be32(at);
        const auto type = word >> 24;
        if (type > 1) throw AssetError("invalid FST entry type");
        const auto name_offset = checked_add(strings, word & 0x00ffffffu);
        fst.check(name_offset, 1);
        const auto name = fst.cstring(name_offset, std::min<std::size_t>(256, fst.size()-name_offset));
        if (name.empty() || name == "." || name == ".." || name.find_first_of("/\\") != std::string_view::npos)
            throw AssetError("invalid FST name");
        DiscEntry e;
        e.name = std::string(name); e.parent = parents.back(); e.directory = type != 0;
        std::string key = std::to_string(e.parent) + ':';
        for (unsigned char c : name) key.push_back(static_cast<char>(lower(c)));
        if (!names.insert(std::move(key)).second) throw AssetError("ambiguous FST sibling name");
        if (e.directory) {
            e.next = fst.be32(at+8);
            if (fst.be32(at+4) != e.parent || e.next <= i || e.next > entries_[e.parent].next)
                throw AssetError("invalid FST directory extent or parent");
        } else {
            e.next = i+1; e.length = fst.be32(at+8);
            e.byte_offset = std::uint64_t(fst.be32(at+4)) * 4;
        }
        entries_.push_back(std::move(e));
        if (type) {
            if (parents.size() == 64) throw AssetError("FST directory depth exceeds limit");
            parents.push_back(i);
        }
    }
}

const DiscEntry& DiscTable::entry(std::uint32_t index) const {
    if (index >= entries_.size()) throw AssetError("FST entry index outside table");
    return entries_[index];
}

std::optional<std::uint32_t> DiscTable::resolve(std::string_view text, std::uint32_t cwd) const {
    if (!entry(cwd).directory || text.size() > 4096 || text.find('\0') != std::string_view::npos)
        throw AssetError("invalid FST lookup path or directory");
    while (!text.empty()) {
        if (text.front() == '/') { cwd = 0; text.remove_prefix(1); continue; }
        const auto end = text.find('/');
        const auto part = text.substr(0, end);
        if (part == "..") cwd = entry(cwd).parent;
        else if (part != ".") {
            std::optional<std::uint32_t> found;
            for (auto i = cwd+1; i < entry(cwd).next; i = entry(i).next) {
                const auto& e = entry(i);
                if ((end == std::string_view::npos || e.directory) && same(part, e.name)) { found = i; break; }
            }
            if (!found) return {};
            cwd = *found;
        }
        if (end == std::string_view::npos) return cwd;
        text.remove_prefix(end+1);
    }
    return cwd;
}

std::string DiscTable::path(std::uint32_t index) const {
    const auto* e = &entry(index);
    std::string result;
    while (index) {
        result = '/' + e->name + result;
        if (result.size() > 4096) throw AssetError("FST path exceeds native path limit");
        index = e->parent; e = &entry(index);
    }
    return result.empty() ? "/" : result;
}
} // namespace galaxy::assets
