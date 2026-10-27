#pragma once

#include <cstddef>
#include <cstdint>

class JKRHeap;

namespace galaxy::compat {

// Bootstrap and heap-tree changes require quiesced users and one owner thread.
bool configure_heap_arena(void* storage, std::size_t size) noexcept;
bool take_heap_arena(char** storage, std::uint32_t* size) noexcept;
bool reset_heap_arena_configuration() noexcept;

class HeapAllocationScope {
public:
    explicit HeapAllocationScope(JKRHeap* heap) noexcept;
    ~HeapAllocationScope();
    HeapAllocationScope(const HeapAllocationScope&) = delete;
    HeapAllocationScope& operator=(const HeapAllocationScope&) = delete;
private:
    JKRHeap* previous_heap_;
    bool previous_enabled_;
};

class HostAllocationScope {
public:
    HostAllocationScope() noexcept;
    ~HostAllocationScope();
    HostAllocationScope(const HostAllocationScope&) = delete;
    HostAllocationScope& operator=(const HostAllocationScope&) = delete;
private:
    bool previous_;
};
bool heap_allocation_enabled() noexcept;
void* try_heap_allocate(std::size_t size, int alignment, JKRHeap* heap) noexcept;
void* try_standard_heap_allocate(std::size_t size, int alignment) noexcept;
bool heap_error_handler_enabled() noexcept;
void release_owned_allocation(void* pointer) noexcept;

void heap_report(const char* format, ...) __attribute__((format(printf, 1, 2)));
[[noreturn]] void heap_panic(const char* file, int line, const char* message);

} // namespace galaxy::compat
