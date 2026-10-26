#pragma once
#include <cstddef>
class JKRHeap;

namespace galaxy::platform {
// Raw or Yaz0 member bytes -> one owned game-heap allocation; no archive ownership transfer.
void* decompress_archive_member(const void* source, std::size_t size, JKRHeap* heap, int alignment);
} // namespace galaxy::platform
