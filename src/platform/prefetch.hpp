#pragma once

#include <cstdint>

namespace galaxy {

inline void prefetch(const void* object, std::intptr_t offset = 0) {
    __builtin_prefetch(reinterpret_cast<const void*>(reinterpret_cast<std::intptr_t>(object) + offset));
}

// `index` itself near the end. Branchless, so that the profile of the calling loop stays valid.
inline int ahead(int index, int count, int distance) {
    return index + (((index + distance - count) >> 31) & distance);
}

} // namespace galaxy
