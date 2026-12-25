#pragma once
#include <cstddef>
#include <cstdint>
class JKRHeap;

namespace galaxy::platform {
// Raw or Yaz0 member bytes to one allocation from heap, which the caller owns.
void* decompress_archive_member(const void* source, std::size_t size, JKRHeap* heap, int alignment);
void* decompress_archive_member(const void* source, std::size_t size, JKRHeap* heap, int alignment,
                                std::uint32_t* output_size);
} // namespace galaxy::platform
