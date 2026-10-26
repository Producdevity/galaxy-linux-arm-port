#include "compat/native_heap.hpp"
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <cerrno>
#include <climits>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace {
char* arena_storage;
std::uint32_t arena_size;
thread_local bool scoped_allocations;
thread_local bool suppress_heap_errors;

class HeapErrorSuppression {
public:
    HeapErrorSuppression() noexcept : previous_(suppress_heap_errors) { suppress_heap_errors = true; }
    ~HeapErrorSuppression() { suppress_heap_errors = previous_; }
private:
    bool previous_;
};

void check_mutex(int result) {
    if (result) {
        std::fprintf(stderr, "Native heap mutex failed: %d\n", result);
        std::abort();
    }
}
}

extern "C" void OSInitMutex(OSMutex* mutex) {
    pthread_mutexattr_t attributes;
    check_mutex(pthread_mutexattr_init(&attributes));
    check_mutex(pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE));
    check_mutex(pthread_mutex_init(&mutex->native, &attributes));
    check_mutex(pthread_mutexattr_destroy(&attributes));
}
extern "C" void OSDestroyMutex(OSMutex* mutex) { check_mutex(pthread_mutex_destroy(&mutex->native)); }
extern "C" void OSLockMutex(OSMutex* mutex) { check_mutex(pthread_mutex_lock(&mutex->native)); }
extern "C" void OSUnlockMutex(OSMutex* mutex) {
    const int result = pthread_mutex_unlock(&mutex->native);
    // The original OS operation ignores an unlock by a non-owner.
    if (result != EPERM) check_mutex(result);
}
extern "C" BOOL OSTryLockMutex(OSMutex* mutex) {
    const int result = pthread_mutex_trylock(&mutex->native);
    if (result == EBUSY) return false;
    check_mutex(result);
    return true;
}

namespace galaxy::compat {
bool configure_heap_arena(void* storage, std::size_t size) noexcept {
    if (!storage || JKRHeap::sRootHeap || arena_storage || size > INT32_MAX) return false;
    const auto address = reinterpret_cast<std::uintptr_t>(storage);
    if (size > UINTPTR_MAX - address) return false;
    const auto padding = (-address) & std::uintptr_t{31};
    if (padding >= size) return false;
    const auto available = (size - padding) & ~std::size_t{31};
    constexpr std::size_t reservation = (sizeof(JKRExpHeap) + 31) & ~std::size_t{31};
    if (available < reservation + sizeof(JKRExpHeap::CMemBlock)) return false;
    arena_storage = static_cast<char*>(storage) + padding;
    arena_size = static_cast<std::uint32_t>(available);
    return true;
}

bool take_heap_arena(char** storage, std::uint32_t* size) noexcept {
    if (!arena_storage || !storage || !size) return false;
    *storage = arena_storage;
    *size = arena_size;
    JKRHeap::mCodeStart = nullptr;
    JKRHeap::mCodeEnd = nullptr;
    JKRHeap::mUserRamStart = arena_storage;
    JKRHeap::mUserRamEnd = arena_storage + arena_size;
    JKRHeap::mMemorySize = arena_size;
    arena_storage = nullptr;
    arena_size = 0;
    return true;
}

HeapAllocationScope::HeapAllocationScope(JKRHeap* heap) noexcept
    : previous_heap_(JKRHeap::sCurrentHeap), previous_enabled_(scoped_allocations) {
    JKRHeap::sCurrentHeap = heap;
    scoped_allocations = true;
}
HeapAllocationScope::~HeapAllocationScope() {
    JKRHeap::sCurrentHeap = previous_heap_;
    scoped_allocations = previous_enabled_;
}
bool heap_allocation_enabled() noexcept { return scoped_allocations; }

void* try_heap_allocate(std::size_t size, int alignment, JKRHeap* heap) noexcept {
    if (size > INT32_MAX || alignment == INT_MIN) return nullptr;
    unsigned value = alignment < 0 ? static_cast<unsigned>(-alignment) : static_cast<unsigned>(alignment);
    if (value && (value & (value - 1))) return nullptr;
    if (value < alignof(std::max_align_t)) value = alignof(std::max_align_t);
    const int native_alignment = alignment < 0 ? -static_cast<int>(value) : static_cast<int>(value);
    try {
        return JKRHeap::alloc(static_cast<u32>(size), native_alignment, heap);
    } catch (...) {
        return nullptr;
    }
}

void* try_standard_heap_allocate(std::size_t size, int alignment) noexcept {
    HeapErrorSuppression suppression;
    return try_heap_allocate(size, alignment, nullptr);
}

bool heap_error_handler_enabled() noexcept { return !suppress_heap_errors; }

void release_owned_allocation(void* pointer) noexcept {
    if (!pointer) return;
    if (auto* heap = JKRHeap::findFromRoot(pointer)) heap->free(pointer);
    else std::free(pointer);
}

void heap_report(const char* format, ...) {
    va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
}
[[noreturn]] void heap_panic(const char* file, int line, const char* message) {
    std::fprintf(stderr, "Petari heap failure at %s:%d: %s\n", file, line, message);
    std::abort();
}
} // namespace galaxy::compat

JKRHeap* JKRHeap::sGameHeap;
void JKRHeap::destroy() { do_destroy(); }
s32 JKRHeap::resize(void* pointer, u32 size, JKRHeap* heap) {
    if (!heap) heap = findFromRoot(pointer);
    return heap ? heap->do_resize(pointer, size) : -1;
}
s32 JKRHeap::getSize(void* pointer, JKRHeap* heap) {
    if (!heap) heap = findFromRoot(pointer);
    return heap ? heap->do_getSize(pointer) : -1;
}
void JKRHeap::fillMemory(void* pointer, u32 size, u8 value) { std::memset(pointer, value, size); }
void JKRHeap::fillMemory(u8* pointer, u32 size, u8 value) { std::memset(pointer, value, size); }
bool JKRHeap::checkMemoryFilled(void* pointer, u32 size, u8 value) {
    const auto* bytes = static_cast<const u8*>(pointer);
    for (u32 i = 0; i < size; ++i) if (bytes[i] != value) return false;
    return true;
}
bool JKRHeap::checkMemoryFilled(u8* pointer, u32 size, u8 value) {
    return checkMemoryFilled(static_cast<void*>(pointer), size, value);
}

void* operator new(std::size_t size, int alignment) noexcept {
    return galaxy::compat::try_heap_allocate(size, alignment, nullptr);
}
void* operator new(std::size_t size, JKRHeap* heap) noexcept {
    return galaxy::compat::try_heap_allocate(size, 0, heap);
}
void* operator new(std::size_t size, JKRHeap* heap, int alignment) noexcept {
    return galaxy::compat::try_heap_allocate(size, alignment, heap);
}
void* operator new[](std::size_t size, int alignment) noexcept {
    return galaxy::compat::try_heap_allocate(size, alignment, nullptr);
}
void* operator new[](std::size_t size, JKRHeap* heap, int alignment) noexcept {
    return galaxy::compat::try_heap_allocate(size, alignment, heap);
}
void operator delete(void* pointer, int) noexcept { JKRHeap::free(pointer, nullptr); }
void operator delete(void* pointer, JKRHeap* heap) noexcept { JKRHeap::free(pointer, heap); }
void operator delete(void* pointer, JKRHeap* heap, int) noexcept { JKRHeap::free(pointer, heap); }
void operator delete[](void* pointer, int) noexcept { JKRHeap::free(pointer, nullptr); }
void operator delete[](void* pointer, JKRHeap* heap, int) noexcept { JKRHeap::free(pointer, heap); }

namespace {
void* allocate_aligned_heap(std::size_t size, std::align_val_t type_alignment, JKRHeap* heap, int alignment) noexcept {
    if (alignment == INT_MIN) return nullptr;
    std::size_t requested = alignment < 0 ? -alignment : alignment;
    if (requested && (requested & (requested - 1))) return nullptr;
    if (requested < static_cast<std::size_t>(type_alignment)) requested = static_cast<std::size_t>(type_alignment);
    if (requested > INT_MAX) return nullptr;
    const int effective = alignment < 0 ? -static_cast<int>(requested) : static_cast<int>(requested);
    return galaxy::compat::try_heap_allocate(size, effective, heap);
}
}
void* operator new(std::size_t size, std::align_val_t type_alignment, int alignment) noexcept {
    return allocate_aligned_heap(size, type_alignment, nullptr, alignment);
}
void operator delete(void* pointer, std::align_val_t, int alignment) noexcept { JKRHeap::free(pointer, nullptr); }
void* operator new(std::size_t size, std::align_val_t type_alignment, JKRHeap* heap) noexcept {
    return allocate_aligned_heap(size, type_alignment, heap, 0);
}
void operator delete(void* pointer, std::align_val_t, JKRHeap* heap) noexcept { JKRHeap::free(pointer, heap); }
void* operator new(std::size_t size, std::align_val_t type_alignment, JKRHeap* heap, int alignment) noexcept {
    return allocate_aligned_heap(size, type_alignment, heap, alignment);
}
void operator delete(void* pointer, std::align_val_t, JKRHeap* heap, int alignment) noexcept { JKRHeap::free(pointer, heap); }
void* operator new[](std::size_t size, std::align_val_t type_alignment, int alignment) noexcept {
    return allocate_aligned_heap(size, type_alignment, nullptr, alignment);
}
void operator delete[](void* pointer, std::align_val_t, int alignment) noexcept { JKRHeap::free(pointer, nullptr); }
void* operator new[](std::size_t size, std::align_val_t type_alignment, JKRHeap* heap, int alignment) noexcept {
    return allocate_aligned_heap(size, type_alignment, heap, alignment);
}
void operator delete[](void* pointer, std::align_val_t, JKRHeap* heap, int alignment) noexcept { JKRHeap::free(pointer, heap); }
