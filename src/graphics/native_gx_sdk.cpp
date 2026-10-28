#include "graphics/native_gx_sdk.hpp"
#include "compat/native_heap.hpp"
#include "graphics/native_gx_writer.h"
#include "graphics/native_gx_startup.h"
#include <revolution/gx/GXRegs.h>

#include "revolution/gx.h"
#include "graphics/native_gx_texture.h"
#include "graphics/native_gx_state.h"
#undef gx

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <iterator>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace {
GXData sdk_data{};
std::atomic<bool> abort_requested{false};
std::mutex binding_mutex;
thread_local galaxy::gx::NativeGx* bound_context = nullptr;
galaxy::gx::NativeGx& current() {
    if (!bound_context) std::abort();
    return *bound_context;
}
bool pointer_range(const void* source, std::size_t bytes) {
    const auto address = reinterpret_cast<std::uintptr_t>(source);
    return source && bytes && bytes <= std::numeric_limits<std::uintptr_t>::max() - address;
}
}

extern "C" { GXData* const __GXData = &sdk_data; }

namespace galaxy::gx {
NativeSource register_bound_source(const void* data, std::size_t bytes, SourceEncoding encoding) { return current().register_source(data, bytes, encoding); }
std::shared_ptr<const NativeSource> share_bound_source(const void* data, std::size_t bytes, SourceEncoding encoding) { return current().share_source(data, bytes, encoding); }
NativeSource register_bound_texture_storage(void* data, std::size_t bytes) { return current().register_texture_storage(data, bytes); }
FramebufferView bound_framebuffer(const void* data) { return current().framebuffer(data); }
void request_gpu_abort() noexcept { abort_requested.store(true, std::memory_order_release); }
struct SourceRegistry {
    std::recursive_mutex mutex;
    const std::thread::id owner = std::this_thread::get_id();
    struct Region {
        const std::uint8_t* data;
        std::size_t size;
        SourceEncoding encoding;
        std::uint8_t* writable = nullptr;
    };
    using Regions = std::map<std::uint32_t, Region>;
    Regions regions;
    std::map<std::uintptr_t, Regions::iterator> by_pointer;
    std::map<std::uintptr_t, std::weak_ptr<const NativeSource>> shared;
    Regions::iterator native_region(std::uintptr_t pointer) {
        auto next = by_pointer.upper_bound(pointer);
        if (next == by_pointer.begin()) return regions.end();
        const auto found = std::prev(next);
        return pointer - found->first < found->second->second.size ? found->second : regions.end();
    }
    Regions::iterator native_overlap(std::uintptr_t pointer, std::size_t bytes) {
        const auto next = by_pointer.lower_bound(pointer);
        if (next != by_pointer.begin()) {
            const auto previous = std::prev(next);
            if (pointer < previous->first + previous->second->second.size && previous->first < pointer + bytes)
                return previous->second;
        }
        return next != by_pointer.end() && next->first < pointer + bytes ? next->second : regions.end();
    }
    std::size_t bytes = 0;
    std::uint64_t next = 32;
    std::vector<std::pair<std::uint32_t, std::size_t>> released_writable;
    NativeError mutation_error = NativeError::none;
    unsigned reading = 0;
};

NativeSource::NativeSource(std::weak_ptr<SourceRegistry> registry, std::uint32_t token)
    : registry_(std::move(registry)), token_(token) {}
NativeSource::~NativeSource() { reset(); }
NativeSource::NativeSource(NativeSource&& other) noexcept
    : registry_(std::move(other.registry_)), token_(other.token_) { other.token_ = 0; }
NativeSource& NativeSource::operator=(NativeSource&& other) noexcept {
    if (this != &other) {
        reset();
        registry_ = std::move(other.registry_);
        token_ = other.token_;
        other.token_ = 0;
    }
    return *this;
}
void NativeSource::reset() noexcept {
    if (auto registry = registry_.lock()) {
        std::lock_guard<std::recursive_mutex> lock(registry->mutex);
        if (registry->owner == std::this_thread::get_id() && registry->reading)
            registry->mutation_error = NativeError::reentrant_call;
        const auto found = registry->regions.find(token_);
        if (found != registry->regions.end()) {
            const auto pointer = reinterpret_cast<std::uintptr_t>(found->second.data);
            if (found->second.writable) {
                // Host storage: a lost notice only delays freeing a resident copy's GPU texture.
                galaxy::compat::HostAllocationScope host;
                try { registry->released_writable.emplace_back(found->first, found->second.size); } catch (...) {}
            }
            registry->shared.erase(pointer);
            registry->by_pointer.erase(pointer);
            registry->bytes -= found->second.size;
            registry->regions.erase(found);
        }
    }
    token_ = 0;
    registry_.reset();
}

struct NativeGx::Impl {
    NativeLimits limits;
    GpuCompletionBackend* completion;
    GXDrawSyncCallback draw_sync = nullptr;
    GXDrawDoneCallback draw_done = nullptr;
    std::shared_ptr<SourceRegistry> registry = std::make_shared<SourceRegistry>();
    EfbClearBackend* clear = nullptr;
    EfbDepthBackend* depth = nullptr;
    DisplayCopyBackend* display_copy = nullptr;
    TextureCopyBackend* texture_copy = nullptr;
    struct Framebuffer { std::uint8_t* data; std::size_t capacity; unsigned width=0,height=0; std::size_t stride=0; };
    std::vector<Framebuffer> framebuffers;
    struct ForwardSink final : CommandSink {
        NativeGx& context;
        CommandSink& destination;
        ForwardSink(NativeGx& value, CommandSink& sink) : context(value), destination(sink) {}
        bool draw(const State& state, const Draw& command, MemoryReader& memory) override {
            std::lock_guard<std::recursive_mutex> lock(context.impl_->registry->mutex);
            struct DrawScope { bool& active; ~DrawScope() { active = false; } } scope{context.impl_->drawing};
            context.impl_->drawing = true;
            return destination.draw(state, command, memory) && context.error() == NativeError::none;
        }
        bool bp_write(const State& state, std::uint8_t address, std::uint32_t value) override {
            return destination.bp_write(state, address, value) && context.error() == NativeError::none;
        }
        bool invalidate_vertices() override {
            return destination.invalidate_vertices() && context.error() == NativeError::none;
        }
    } forward;
    Decoder decoder;
    NativeError error = NativeError::none;
    struct StartupSource { const void* data; std::size_t size; NativeSource lease; };
    std::vector<StartupSource> startup_sources;
    alignas(8) GXFifoObj startup_fifo{};
    std::array<std::uint16_t,5> poke{};
    GXData cache{};
    GXData saved{};
    std::uint8_t* recording = nullptr;
    std::size_t capacity = 0;
    std::size_t recorded = 0;
    bool save_context = false;
    bool dispatching = false;
    bool drawing = false;
    bool resource_callback = false;
    bool texture_initialized = false;
    bool bound = false;
    struct DeferredSync { std::uint16_t token; int snapshot; GXDrawSyncCallback callback; };
    std::vector<DeferredSync> deferred_syncs;
    bool running_syncs = false;
    std::thread::id thread = std::this_thread::get_id();
    Impl(NativeGx& memory, CommandSink& sink, NativeLimits value, GpuCompletionBackend* gpu)
        : limits(value), completion(gpu), forward(memory, sink), decoder(memory, forward, value.decoder) {
        cache.vNumNot = 1;
        cache.bpSentNot = 1;
        cache.dlSaveContext = 1;
    }
};

NativeGx::NativeGx(CommandSink& sink, NativeLimits limits, GpuCompletionBackend* completion, EfbClearBackend* clear, DisplayCopyBackend* copy, TextureCopyBackend* texture_copy, EfbDepthBackend* depth)
    : impl_(std::make_unique<Impl>(*this, sink, limits, completion)) {
    impl_->clear = clear;
    impl_->display_copy = copy;
    impl_->texture_copy = texture_copy;
    impl_->depth = depth;
    if (!limits.max_sources || !limits.max_source_bytes || !limits.max_recording_bytes ||
        limits.token_end <= 32 || limits.token_end > 0x40000000 || (limits.token_end & 31)) {
        fail(NativeError::invalid_source);
    }
}
void NativeGx::clear_efb(int x, int y, int width, int height, std::array<std::uint8_t,4> color) {
    if (!impl_->bound || !enter_sdk() || recording()) throw std::logic_error("invalid EFB clear boundary");
    if (!impl_->clear) throw std::logic_error("native EFB clear backend required");
    galaxy::compat::HostAllocationScope host;
    __GXSetDirtyState();
    if (!finish()) throw std::runtime_error("native GX command stream failed before EFB clear");
    const auto plan = plan_efb_clear(state(), x, y, width, height, color);
    impl_->dispatching = true;
    try { impl_->clear->clear_efb(plan); }
    catch (...) { impl_->dispatching = false; fail(NativeError::processing_exception); throw; }
    impl_->dispatching = false;
}
void NativeGx::register_framebuffer(void *data, std::size_t capacity) {
    if (!impl_->bound || !enter_sdk() || recording())
        throw std::logic_error("invalid native XFB registration");
    if (!pointer_range(data, capacity) || (reinterpret_cast<std::uintptr_t>(data) & 31) || (capacity & 31) ||
        capacity > 1024 * 1024)
        throw std::invalid_argument("invalid native XFB storage");
    galaxy::compat::HostAllocationScope host;
    const auto pointer = reinterpret_cast<std::uintptr_t>(data);
    for (const auto &f : impl_->framebuffers) {
        if (f.data == data && f.capacity == capacity)
            return;
        const auto base = reinterpret_cast<std::uintptr_t>(f.data);
        if (pointer < base + f.capacity && base < pointer + capacity)
            throw std::invalid_argument("overlapping native XFB storage");
    }
    if (impl_->framebuffers.size() == 3)
        throw std::runtime_error("native XFB buffer limit exceeded");
    impl_->framebuffers.push_back({static_cast<std::uint8_t *>(data), capacity});
}
FramebufferView NativeGx::framebuffer(const void *data) const {
    if (!impl_->bound || impl_->thread != std::this_thread::get_id() || error() != NativeError::none)
        throw std::logic_error("invalid native XFB access");
    for (const auto &f : impl_->framebuffers)
        if (f.data == data && f.width)
            return {{f.data, f.capacity}, f.width, f.height, f.stride};
    throw std::runtime_error("VI framebuffer has no completed native display copy");
}
void NativeGx::peek_depth(std::uint16_t x, std::uint16_t y, std::uint32_t* output) {
    if (!impl_->bound || !enter_sdk() || recording())
        throw std::logic_error("invalid native depth-read boundary");
    if (!output || x >= 640 || y >= 456) throw std::invalid_argument("invalid native depth-read destination");
    if (!impl_->depth) throw std::logic_error("native depth-read backend required");
    galaxy::compat::HostAllocationScope host;
    __GXSetDirtyState();
    if (!finish()) throw std::runtime_error("native GX stream failed before depth read");
    impl_->dispatching = true;
    try {
        const auto value = impl_->depth->peek_depth(x,y);
        if (value > 0xffffff || error() != NativeError::none)
            throw std::runtime_error("depth backend violated native D24 boundary");
        *output = value;
    } catch (...) {
        impl_->dispatching = false;
        fail(NativeError::processing_exception);
        throw;
    }
    impl_->dispatching = false;
}
void NativeGx::copy_display(void *destination, bool clear) {
    if (!impl_->bound || !enter_sdk() || recording())
        throw std::logic_error("invalid native display-copy boundary");
    run_deferred_syncs();
    if (!impl_->display_copy)
        throw std::logic_error("native display-copy backend required");
    galaxy::compat::HostAllocationScope host;
    auto found = std::find_if(impl_->framebuffers.begin(), impl_->framebuffers.end(),
                              [&](const auto &f) { return f.data == destination; });
    if (found == impl_->framebuffers.end())
        throw std::invalid_argument("unregistered display-copy destination");
    __GXSetDirtyState();
    if (!finish())
        throw std::runtime_error("native GX command stream failed before display copy");
    const auto plan = plan_display_copy(
        state(), {sdk_data.cpDispSrc, sdk_data.cpDispSize, sdk_data.cpDispStride, sdk_data.cpDisp}, clear);
    if (display_copy_bytes(plan) > found->capacity)
        throw std::invalid_argument("display copy exceeds registered XFB");
    impl_->dispatching = true;
    try {
        impl_->display_copy->copy_display(plan, found->data, found->capacity);
        if (error() != NativeError::none)
            throw std::runtime_error("display-copy backend violated the native GX boundary");
    } catch (...) {
        impl_->dispatching = false;
        fail(NativeError::processing_exception);
        throw;
    }
    impl_->dispatching = false;
    found->width = plan.width;
    found->height = plan.height;
    found->stride = plan.stride;
}
void NativeGx::copy_texture(void* destination, bool clear) {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    if (!impl_->bound || !enter_sdk() || recording())
        throw std::logic_error("invalid native texture-copy boundary");
    if (!impl_->texture_copy) throw std::logic_error("native texture-copy backend required");
    galaxy::compat::HostAllocationScope host;
    const auto address = reinterpret_cast<std::uintptr_t>(destination);
    std::uint8_t* writable = nullptr;
    std::size_t capacity = 0;
    std::uint32_t token = 0;
    for (const auto& entry : impl_->registry->regions) {
        const auto& r = entry.second;
        const auto base = reinterpret_cast<std::uintptr_t>(r.data);
        if (r.writable && address >= base && address-base < r.size) {
            writable = r.writable+(address-base);
            capacity = r.size-(address-base);
            token = entry.first + static_cast<std::uint32_t>(address-base);
            break;
        }
    }
    if (!writable || (address & 31))
        throw std::invalid_argument("texture-copy destination requires registered writable storage");
    __GXSetDirtyState();
    if (!finish()) throw std::runtime_error("native GX command stream failed before texture copy");
    const auto plan = plan_texture_copy(state(),
        {sdk_data.cpTexSrc,sdk_data.cpTexSize,sdk_data.cpTexStride,sdk_data.cpTex,sdk_data.cpTexZ != 0},clear);
    if (texture_copy_bytes(plan) > capacity)
        throw std::invalid_argument("texture copy exceeds registered storage");
    impl_->dispatching = true;
    ++impl_->registry->reading;
    try {
        release_writable();
        impl_->texture_copy->copy_texture_resident(plan,writable,capacity,token);
        if (error() != NativeError::none) throw std::runtime_error("texture-copy backend violated native GX boundary");
    } catch (...) { --impl_->registry->reading; impl_->dispatching = false; fail(NativeError::processing_exception); throw; }
    --impl_->registry->reading;
    impl_->dispatching = false;
}
GXDrawSyncCallback NativeGx::set_draw_sync_callback(GXDrawSyncCallback callback) {
    if (!enter_sdk() || recording()) throw std::logic_error("invalid draw-sync callback registration");
    const auto previous = impl_->draw_sync; impl_->draw_sync = callback; return previous;
}
GXDrawDoneCallback NativeGx::set_draw_done_callback(GXDrawDoneCallback callback) {
    if (!enter_sdk() || recording()) throw std::logic_error("invalid draw-done callback registration");
    const auto previous = impl_->draw_done; impl_->draw_done = callback; return previous;
}
void NativeGx::wait_until_gpu_idle() {
    if (!impl_->bound || !enter_sdk() || recording()) throw std::logic_error("invalid native GPU completion boundary");
    if (!impl_->completion) throw std::logic_error("native GPU completion backend required");
    galaxy::compat::HostAllocationScope platform_allocations;
    GXFlush();
    if (!finish()) throw std::runtime_error("native GX command stream failed before completion");
    impl_->dispatching = true;
    try {
        if (abort_requested.exchange(false, std::memory_order_acq_rel))
            throw std::runtime_error("native GPU watchdog requested abort before completion");
        impl_->completion->wait_until_idle();
        if (abort_requested.exchange(false, std::memory_order_acq_rel))
            throw std::runtime_error("native GPU watchdog requested abort during completion");
    }
    catch (...) { impl_->dispatching = false; fail(NativeError::processing_exception); throw; }
    impl_->dispatching = false;
    run_deferred_syncs();
}
void NativeGx::run_deferred_syncs() {
    if (impl_->running_syncs || impl_->deferred_syncs.empty()) return;
    impl_->running_syncs = true;
    struct Scope { NativeGx& gx; ~Scope() {
        gx.impl_->running_syncs = false;
        if (gx.impl_->depth) { gx.impl_->depth->select_depth_snapshot(-1); gx.impl_->depth->release_depth_snapshots(); }
    } } scope{*this};
    // Hardware delivers every draw-sync interrupt before a later completion wait
    // returns; the callbacks see the EFB depth as of their token.
    for (std::size_t i = 0; i < impl_->deferred_syncs.size(); ++i) {
        const auto sync = impl_->deferred_syncs[i];
        impl_->depth->select_depth_snapshot(sync.snapshot);
        if (sync.callback) sync.callback(sync.token);
    }
    impl_->deferred_syncs.clear();
}
void NativeGx::signal_draw_sync(std::uint16_t token) {
    if (impl_->draw_sync && impl_->depth && !impl_->running_syncs) {
        if (!impl_->bound || !enter_sdk() || recording()) throw std::logic_error("invalid native draw-sync boundary");
        galaxy::compat::HostAllocationScope host;
        GXFlush();
        if (!finish()) throw std::runtime_error("native GX command stream failed before draw sync");
        impl_->dispatching = true;
        int snapshot = -1;
        try { snapshot = impl_->depth->snapshot_depth(); }
        catch (...) { impl_->dispatching = false; fail(NativeError::processing_exception); throw; }
        impl_->dispatching = false;
        if (snapshot >= 0) { impl_->deferred_syncs.push_back({token, snapshot, impl_->draw_sync}); return; }
    }
    wait_until_gpu_idle();
    if (impl_->draw_sync) impl_->draw_sync(token);
}
void NativeGx::signal_draw_done() {
    wait_until_gpu_idle();
    if (impl_->draw_done) impl_->draw_done();
}
NativeGx::~NativeGx() {
    if (impl_->bound) std::abort();
}
void NativeGx::fail(NativeError error) noexcept {
    if (this->error() == NativeError::none) impl_->error = error;
}
NativeError NativeGx::error() const {
    if (impl_->error != NativeError::none) return impl_->error;
    if (impl_->registry->mutation_error != NativeError::none) return impl_->registry->mutation_error;
    if (impl_->decoder.status().error == Error::processing_exception) return NativeError::processing_exception;
    return impl_->decoder.status() ? NativeError::none : NativeError::decoder_failure;
}
const Status& NativeGx::decoder_status() const { return impl_->decoder.status(); }
const State& NativeGx::state() const { return impl_->decoder.state(); }
std::size_t NativeGx::source_count() const {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    return impl_->registry->regions.size();
}
std::size_t NativeGx::source_bytes() const {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    return impl_->registry->bytes;
}
bool NativeGx::recording() const { return impl_->recording != nullptr; }

NativeSource NativeGx::register_source(const void* source, std::size_t bytes, SourceEncoding encoding) {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    galaxy::compat::HostAllocationScope platform_allocations;
    if (error() != NativeError::none) return {};
    auto& registry = *impl_->registry;
    if (impl_->dispatching || registry.reading) { fail(NativeError::reentrant_call); return {}; }
    const auto unit = encoding == SourceEncoding::native_u16 ? 2u :
        (encoding == SourceEncoding::native_u32 || encoding == SourceEncoding::native_f32 ? 4u : 1u);
    if (!pointer_range(source, bytes) || bytes % unit ||
        (encoding != SourceEncoding::canonical_big_endian && encoding != SourceEncoding::native_u16 &&
         encoding != SourceEncoding::native_u32 && encoding != SourceEncoding::native_f32)) {
        fail(NativeError::invalid_source); return {};
    }
    const auto begin = reinterpret_cast<std::uintptr_t>(source);
    const auto overlap = registry.native_overlap(begin, bytes);
    if (overlap != registry.regions.end()) {
        fail(NativeError::overlapping_source); return {};
    }
    if (registry.regions.size() >= impl_->limits.max_sources ||
        bytes > impl_->limits.max_source_bytes - registry.bytes) {
        fail(NativeError::source_limit); return {};
    }
    if (bytes > impl_->limits.token_end) { fail(NativeError::token_exhausted); return {}; }
    const auto reserved = (std::uint64_t{bytes} + 31) & ~std::uint64_t{31};
    if (reserved > impl_->limits.token_end - registry.next) {
        fail(NativeError::token_exhausted); return {};
    }
    const auto token = static_cast<std::uint32_t>(registry.next);
    try {
        const auto region = registry.regions.emplace(token, SourceRegistry::Region{
            static_cast<const std::uint8_t*>(source), bytes, encoding}).first;
        try {
            if (!registry.by_pointer.emplace(begin, region).second)
                throw std::logic_error("duplicate native source index");
        } catch (...) { registry.regions.erase(region); throw; }
    } catch (...) { fail(NativeError::processing_exception); throw; }
    registry.next += reserved;
    registry.bytes += bytes;
    return NativeSource(impl_->registry, token);
}

NativeSource NativeGx::register_texture_storage(void* data, std::size_t bytes) {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    if (!pointer_range(data,bytes) || (reinterpret_cast<std::uintptr_t>(data) & 31) || (bytes & 31)) {
        fail(NativeError::invalid_source); return {};
    }
    auto lease = register_source(data,bytes,SourceEncoding::canonical_big_endian);
    if (lease) impl_->registry->regions.at(lease.token()).writable = static_cast<std::uint8_t*>(data);
    return lease;
}

std::shared_ptr<const NativeSource> NativeGx::share_source(const void* data, std::size_t bytes, SourceEncoding encoding) {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    galaxy::compat::HostAllocationScope allocations;
    if (error() != NativeError::none) return {};
    if (impl_->dispatching || impl_->registry->reading) { fail(NativeError::reentrant_call); return {}; }
    const auto key = reinterpret_cast<std::uintptr_t>(data);
    const auto found = impl_->registry->shared.find(key);
    if (found != impl_->registry->shared.end()) if (auto lease = found->second.lock()) {
        const auto region = impl_->registry->regions.find(lease->token());
        if (region != impl_->registry->regions.end() && region->second.size == bytes && region->second.encoding == encoding)
            return lease;
        fail(NativeError::overlapping_source); return {};
    }
    auto lease = register_source(data, bytes, encoding);
    if (!lease) return {};
    auto result = std::make_shared<NativeSource>(std::move(lease));
    impl_->registry->shared.emplace(key, result);
    return result;
}
ByteView NativeGx::view(std::uint32_t address, std::size_t bytes) {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    if (error() != NativeError::none) return {};
    const auto& regions = impl_->registry->regions;
    auto found = regions.upper_bound(address);
    if (found == regions.begin()) return {};
    --found;
    const auto& region = found->second;
    const auto offset = std::size_t{address - found->first};
    if (region.encoding != SourceEncoding::canonical_big_endian ||
        offset > region.size || bytes > region.size - offset) return {};
    return {region.data + offset, bytes};
}

MemoryArrayView NativeGx::array_view(std::uint32_t address) {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    if (error() != NativeError::none || !impl_->drawing ||
        impl_->thread != std::this_thread::get_id()) return {};
    const auto& regions = impl_->registry->regions;
    auto found = regions.upper_bound(address);
    if (found == regions.begin()) return {};
    --found;
    const auto& region = found->second;
    const auto offset = std::size_t{address - found->first};
    const auto unit = region.encoding == SourceEncoding::canonical_big_endian ? 0u :
        region.encoding == SourceEncoding::native_u16 ? 2u : 4u;
    if (offset >= region.size || (unit && offset % unit)) return {};
    // ForwardSink holds the registry lock until the draw callback returns.
    return {{region.data + offset, region.size - offset}, static_cast<std::uint8_t>(unit)};
}

bool NativeGx::copy(std::uint32_t address, std::uint8_t* output, std::size_t bytes) {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    if (error() != NativeError::none || (bytes && !output)) return false;
    auto& registry = *impl_->registry;
    auto found = registry.regions.upper_bound(address);
    if (found == registry.regions.begin()) return false;
    --found;
    const auto& region = found->second;
    const auto offset = std::size_t{address - found->first};
    if (offset > region.size || bytes > region.size - offset) return false;
    if (!bytes) return true;
    if (region.encoding == SourceEncoding::canonical_big_endian) {
        std::memcpy(output, region.data + offset, bytes);
        return true;
    }
    const auto unit = region.encoding == SourceEncoding::native_u16 ? 2u : 4u;
    std::size_t i = 0;
    const auto copy_byte = [&] {
        const auto position = offset + i;
        const auto start = position - position % unit;
        std::uint32_t word;
        if (unit == 2) {
            std::uint16_t short_word;
            std::memcpy(&short_word, region.data + start, 2);
            word = short_word;
        } else {
            std::memcpy(&word, region.data + start, 4);
        }
        output[i++] = static_cast<std::uint8_t>(word >> (8 * (unit - 1 - position % unit)));
    };
    while (i < bytes && (offset + i) % unit) copy_byte();
    if (unit == 2) {
        for (; bytes - i >= 2; i += 2) {
            std::uint16_t word;
            std::memcpy(&word, region.data + offset + i, 2);
            output[i] = static_cast<std::uint8_t>(word >> 8);
            output[i + 1] = static_cast<std::uint8_t>(word);
        }
    } else {
        for (; bytes - i >= 4; i += 4) {
            std::uint32_t word;
            std::memcpy(&word, region.data + offset + i, 4);
            output[i] = static_cast<std::uint8_t>(word >> 24);
            output[i + 1] = static_cast<std::uint8_t>(word >> 16);
            output[i + 2] = static_cast<std::uint8_t>(word >> 8);
            output[i + 3] = static_cast<std::uint8_t>(word);
        }
    }
    while (i < bytes) copy_byte();
    return true;
}

bool NativeGx::retain_startup_source(const void* data, std::size_t size) {
    galaxy::compat::HostAllocationScope platform_allocations;
    if (!enter_sdk()) return false;
    for (const auto& source:impl_->startup_sources)
        if (source.data==data && source.size==size) return true;
    auto lease=register_source(data,size,SourceEncoding::canonical_big_endian);
    if (!lease) return false;
    impl_->startup_sources.push_back({data,size,std::move(lease)});
    return true;
}
GXFifoObj* NativeGx::initialize_startup_fifo(void* data, std::uint32_t size) {
    if (!enter_sdk()) return nullptr;
    if (recording()) {fail(NativeError::recording_state);return nullptr;}
    if (!pointer_range(data,size) || (reinterpret_cast<std::uintptr_t>(data)&31) ||
        size<0x10000 || (size&31)) {fail(NativeError::invalid_source);return nullptr;}
    __GXFifoObj value{};
    value.base=static_cast<u8*>(data); value.top=value.base+size-4;value.size=size;
    value.hiWatermark=size-0x4000;value.loWatermark=(size/2)&~31u;
    value.rdPtr=data;value.wrPtr=data;value.bind_cpu=GX_TRUE;value.bind_gp=GX_TRUE;
    static_assert(sizeof(value)<=sizeof(impl_->startup_fifo));
    std::memset(&impl_->startup_fifo,0,sizeof(impl_->startup_fifo));
    std::memcpy(&impl_->startup_fifo,&value,sizeof(value));
    return &impl_->startup_fifo;
}
std::array<std::uint16_t,5> NativeGx::poke_registers() const {return impl_->poke;}
void NativeGx::set_poke_register(unsigned index,std::uint16_t value) {
    if (!enter_sdk()) return;
    if(index>=impl_->poke.size()) {fail(NativeError::unsupported_state);return;}
    impl_->poke[index]=value;
}

bool NativeGx::enter_sdk() noexcept {
    if (error() != NativeError::none) return false;
    if (impl_->dispatching || impl_->resource_callback) { fail(NativeError::reentrant_call); return false; }
    return true;
}

bool NativeGx::begin_resource_callback() noexcept {
    if (!enter_sdk()) return false;
    impl_->resource_callback = true;
    ++impl_->registry->reading;
    return true;
}
bool NativeGx::end_resource_callback() noexcept {
    impl_->resource_callback = false;
    --impl_->registry->reading;
    return error() == NativeError::none;
}
std::uint32_t NativeGx::canonical_address(const void* source, std::size_t bytes) noexcept {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    if (!enter_sdk()) return 0;
    if (!pointer_range(source, bytes)) { fail(NativeError::invalid_source); return 0; }
    const auto pointer = reinterpret_cast<std::uintptr_t>(source);
    const auto found = impl_->registry->native_region(pointer);
    if (found != impl_->registry->regions.end()) {
        const auto offset = pointer - reinterpret_cast<std::uintptr_t>(found->second.data);
        if (found->second.encoding != SourceEncoding::canonical_big_endian) { fail(NativeError::wrong_encoding); return 0; }
        if (bytes > found->second.size - offset) { fail(NativeError::invalid_source); return 0; }
        const auto token = found->first + static_cast<std::uint32_t>(offset);
        if ((token & 31) || token >= 0x20000000) { fail(NativeError::invalid_source); return 0; }
        return token;
    }
    fail(NativeError::missing_source);
    return 0;
}
void* NativeGx::canonical_pointer(std::uint32_t token, std::size_t bytes) noexcept {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    if (error() != NativeError::none) return nullptr;
    if (impl_->dispatching) { fail(NativeError::reentrant_call); return nullptr; }
    auto found = impl_->registry->regions.upper_bound(token);
    if (found == impl_->registry->regions.begin()) { fail(NativeError::missing_source); return nullptr; }
    --found;
    const auto offset = std::size_t{token - found->first};
    const auto& region = found->second;
    if (region.encoding != SourceEncoding::canonical_big_endian) { fail(NativeError::wrong_encoding); return nullptr; }
    if (offset >= region.size || bytes > region.size - offset) { fail(NativeError::missing_source); return nullptr; }
    return const_cast<std::uint8_t*>(region.data + offset);
}

void NativeGx::write(ByteView bytes) noexcept {
    galaxy::compat::HostAllocationScope platform_allocations;
    if (error() != NativeError::none) return;
    if (impl_->dispatching || impl_->resource_callback) { fail(NativeError::reentrant_call); return; }
    if (bytes.size && !bytes.data) { fail(NativeError::invalid_source); return; }
    if (impl_->recording) {
        if (bytes.size > impl_->capacity - impl_->recorded) { fail(NativeError::recording_overflow); return; }
        if (bytes.size) std::memcpy(impl_->recording + impl_->recorded, bytes.data, bytes.size);
        impl_->recorded += bytes.size;
        return;
    }
    try { if (impl_->decoder.extend_pending(bytes)) return; }
    catch (...) { fail(NativeError::processing_exception); return; }
    impl_->dispatching = true;
    ++impl_->registry->reading;
    try { impl_->decoder.feed(bytes); }
    catch (...) { fail(NativeError::processing_exception); }
    --impl_->registry->reading;
    impl_->dispatching = false;
}

void NativeGx::release_writable() {
    auto& released = impl_->registry->released_writable;
    if (released.empty()) return;
    if (impl_->texture_copy) for (const auto& range : released) impl_->texture_copy->release_resident(range.first, range.second);
    released.clear();
}

bool NativeGx::finish() {
    galaxy::compat::HostAllocationScope platform_allocations;
    if (error() != NativeError::none) return false;
    if (impl_->dispatching || impl_->resource_callback) { fail(NativeError::reentrant_call); return false; }
    if (recording()) { fail(NativeError::recording_state); return false; }
    try { std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex); release_writable(); }
    catch (...) { fail(NativeError::processing_exception); return false; }
    try { impl_->decoder.finish(); }
    catch (...) { fail(NativeError::processing_exception); }
    return error() == NativeError::none;
}

std::uint32_t NativeGx::array_address(unsigned attribute, const void* source) noexcept {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    if (error() != NativeError::none) return 0;
    if (attribute > 15 || impl_->dispatching || impl_->resource_callback) {
        fail(attribute > 15 ? NativeError::invalid_source : NativeError::reentrant_call); return 0;
    }
    const auto pointer = reinterpret_cast<std::uintptr_t>(source);
    const auto found = impl_->registry->native_region(pointer);
    if (found != impl_->registry->regions.end()) {
        const auto offset = pointer - reinterpret_cast<std::uintptr_t>(found->second.data);
        const auto encoding = found->second.encoding;
        const auto unit = encoding == SourceEncoding::native_u16 ? 2u :
            (encoding == SourceEncoding::canonical_big_endian ? 1u : 4u);
        if (offset % unit) { fail(NativeError::invalid_source); return 0; }
        return found->first + static_cast<std::uint32_t>(offset);
    }
    fail(NativeError::missing_source);
    return 0;
}

void NativeGx::begin_list(void* destination, std::size_t capacity) noexcept {
    if (error() != NativeError::none) return;
    if (!enter_sdk()) return;
    if (recording()) { fail(NativeError::recording_state); return; }
    if (!pointer_range(destination, capacity) || capacity > impl_->limits.max_recording_bytes ||
        capacity > std::numeric_limits<std::uint32_t>::max()) {
        fail(NativeError::invalid_source); return;
    }
    if (!finish()) return;
    impl_->saved = sdk_data;
    impl_->save_context = sdk_data.dlSaveContext != 0;
    impl_->recording = static_cast<std::uint8_t*>(destination);
    impl_->capacity = capacity;
    impl_->recorded = 0;
    sdk_data.inDispList = 1;
}

std::uint32_t NativeGx::end_list() noexcept {
    if (impl_->dispatching || impl_->resource_callback) { fail(NativeError::reentrant_call); return 0; }
    if (!recording()) { fail(NativeError::recording_state); return 0; }
    const auto padded = std::max<std::size_t>(32, (impl_->recorded + 31) & ~std::size_t{31});
    if (padded > impl_->capacity) fail(NativeError::recording_overflow);
    if (error() == NativeError::none && padded > impl_->recorded)
        std::memset(impl_->recording + impl_->recorded, 0, padded - impl_->recorded);
    if (impl_->save_context) {
        const auto cp_enable = sdk_data.cpEnable;
        sdk_data = impl_->saved;
        sdk_data.cpEnable = cp_enable;
    }
    sdk_data.inDispList = 0;
    impl_->recording = nullptr;
    impl_->capacity = 0;
    impl_->recorded = 0;
    return error() == NativeError::none ? static_cast<std::uint32_t>(padded) : 0;
}

void NativeGx::call_list(const void* source, std::size_t bytes) noexcept {
    std::lock_guard<std::recursive_mutex> lock(impl_->registry->mutex);
    galaxy::compat::HostAllocationScope platform_allocations;
    if (error() != NativeError::none) return;
    if (impl_->dispatching || impl_->resource_callback) { fail(NativeError::reentrant_call); return; }
    if ((bytes && !pointer_range(source, bytes)) || bytes > std::numeric_limits<std::uint32_t>::max() ||
        bytes > impl_->limits.decoder.max_display_list_bytes) {
        fail(NativeError::invalid_source); return;
    }
    const auto pointer = reinterpret_cast<std::uintptr_t>(source);
    std::uint32_t token = 0;
    const auto found = impl_->registry->native_overlap(pointer, bytes);
    if (found != impl_->registry->regions.end()) {
        const auto base = reinterpret_cast<std::uintptr_t>(found->second.data);
        if (pointer < base || pointer - base > found->second.size || bytes > found->second.size - (pointer - base)) {
            fail(NativeError::invalid_source); return;
        }
        if (found->second.encoding != SourceEncoding::canonical_big_endian) {
            fail(NativeError::wrong_encoding); return;
        }
        token = found->first + static_cast<std::uint32_t>(pointer - base);
    }
    if (recording() && bytes && !token) { fail(NativeError::missing_source); return; }
    if (!recording() && !finish()) return;
    if (token || recording()) {
        const auto size = static_cast<std::uint32_t>(bytes);
        const std::uint8_t command[] = {0x40, static_cast<std::uint8_t>(token >> 24),
            static_cast<std::uint8_t>(token >> 16), static_cast<std::uint8_t>(token >> 8), static_cast<std::uint8_t>(token),
            static_cast<std::uint8_t>(size >> 24), static_cast<std::uint8_t>(size >> 16),
            static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size)};
        write({command, sizeof(command)});
    } else {
        impl_->dispatching = true;
        ++impl_->registry->reading;
        try { impl_->decoder.call_display_list({static_cast<const std::uint8_t*>(source), bytes}); }
        catch (...) { fail(NativeError::processing_exception); }
        --impl_->registry->reading;
        impl_->dispatching = false;
    }
}

NativeGxBinding::NativeGxBinding(NativeGx& context) : context_(context) {
    if (context.impl_->thread != std::this_thread::get_id() || bound_context || !binding_mutex.try_lock())
        throw std::logic_error("GX SDK binding requires its owner thread and exclusive context");
    abort_requested.store(false, std::memory_order_release);
    sdk_data = context.impl_->cache;
    bound_context = &context;
    context.impl_->bound = true;
    if (!context.impl_->texture_initialized) {
        galaxy_gx_initialize_texture_state();
        galaxy_gx_initialize_state();
        context.impl_->texture_initialized = true;
    }
}
NativeGxBinding::~NativeGxBinding() {
    if (bound_context != &context_) std::abort();
    if (context_.recording()) {
        context_.fail(NativeError::recording_state);
        context_.end_list();
    }
    context_.impl_->cache = sdk_data;
    context_.impl_->bound = false;
    bound_context = nullptr;
    binding_mutex.unlock();
}
} // namespace galaxy::gx

extern "C" {
void galaxy_gx_register_framebuffer(void* data, size_t capacity) { current().register_framebuffer(data,capacity); }
void GXPeekZ(u16 x, u16 y, u32* output) { current().peek_depth(x,y,output); }
void GXCopyTex(void* data, GXBool clear) { if(clear!=GX_FALSE && clear!=GX_TRUE) throw std::invalid_argument("invalid texture-copy clear flag");current().copy_texture(data,clear!=GX_FALSE); }
void GXCopyDisp(void* data, GXBool clear) { if(clear!=GX_FALSE && clear!=GX_TRUE) throw std::invalid_argument("invalid display-copy clear flag");current().copy_display(data,clear!=GX_FALSE); }
void galaxy_gx_check_cpu_pointer(const void* pointer) {
    if (!pointer) throw std::invalid_argument("null native GX object");
}
int galaxy_gx_state_check(int condition) {
    if (!condition) current().fail(galaxy::gx::NativeError::invalid_source);
    return condition && current().error() == galaxy::gx::NativeError::none;
}
int galaxy_gx_dirty_allowed(u32 state) {
    if (state & ~u32{0x1fffff1f}) current().fail(galaxy::gx::NativeError::unsupported_state);
    return current().error() == galaxy::gx::NativeError::none;
}
int galaxy_gx_sdk_guard(void) { return current().enter_sdk(); }
void galaxy_gx_clear_efb(int x, int y, int width, int height, u8 r, u8 g, u8 b, u8 a) {
    current().clear_efb(x,y,width,height,{{r,g,b,a}});
}
void galaxy_gx_request_abort(void) { galaxy::gx::request_gpu_abort(); }
int galaxy_gx_begin_resource_callback(void) { return current().begin_resource_callback(); }
int galaxy_gx_end_resource_callback(void) { return current().end_resource_callback(); }
void galaxy_gx_texture_unsupported(void) { current().fail(galaxy::gx::NativeError::unsupported_state); }
void galaxy_gx_texture_exception(void) { current().fail(galaxy::gx::NativeError::processing_exception); }
int galaxy_gx_texture_check(int condition) {
    if (!condition) current().fail(galaxy::gx::NativeError::invalid_source);
    return condition && current().error() == galaxy::gx::NativeError::none;
}
u32 galaxy_gx_texture_address(const void* source, u32 bytes) { return current().canonical_address(source, bytes); }
void* galaxy_gx_texture_pointer(u32 token, u32 bytes) { return current().canonical_pointer(token, bytes); }
void galaxy_gx_write_u8(std::uint8_t value) { current().write({&value, 1}); }
void galaxy_gx_write_u16(std::uint16_t value) {
    const std::uint8_t bytes[] = {static_cast<std::uint8_t>(value >> 8), static_cast<std::uint8_t>(value)};
    current().write({bytes, sizeof(bytes)});
}
void galaxy_gx_write_u32(std::uint32_t value) {
    const std::uint8_t bytes[] = {static_cast<std::uint8_t>(value >> 24), static_cast<std::uint8_t>(value >> 16),
        static_cast<std::uint8_t>(value >> 8), static_cast<std::uint8_t>(value)};
    current().write({bytes, sizeof(bytes)});
}
void galaxy_gx_write_f32(float value) {
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
    std::uint32_t word;
    std::memcpy(&word, &value, 4);
    galaxy_gx_write_u32(word);
}
std::uint32_t galaxy_gx_array_address(unsigned attribute, const void* source) {
    return current().array_address(attribute, source);
}

void __GXSendFlushPrim(void) {
    if (!galaxy_gx_sdk_guard()) return;
    galaxy_gx_write_u8(GX_TRIANGLESTRIP);
    galaxy_gx_write_u16(sdk_data.vNum);
    const auto bytes = std::uint32_t{sdk_data.vNum} * sdk_data.vLim;
    for (std::uint32_t i = 0; i < bytes; i += 4) galaxy_gx_write_u32(0);
    sdk_data.bpSentNot = 1;
}
void GXBegin(GXPrimitive primitive, GXVtxFmt format, u16 count) {
    if (!galaxy_gx_sdk_guard()) return;
    __GXSetDirtyState();
    if (!galaxy_gx_sdk_guard()) return;
    if (!sdk_data.vNumNot && !sdk_data.bpSentNot) __GXSendFlushPrim();
    galaxy_gx_write_u8(static_cast<std::uint8_t>(primitive | format));
    galaxy_gx_write_u16(count);
}
void GXBeginDisplayList(void* list, u32 bytes) {
    if (!galaxy_gx_sdk_guard()) return;
    __GXSetDirtyState();
    current().begin_list(list, bytes);
}
u32 GXEndDisplayList(void) {
    if (current().recording() && galaxy_gx_sdk_guard()) __GXSetDirtyState();
    return current().end_list();
}
void GXCallDisplayList(const void* list, u32 bytes) {
    if (!galaxy_gx_sdk_guard()) return;
    __GXSetDirtyState();
    if (!galaxy_gx_sdk_guard()) return;
    if (!sdk_data.vNumNot && !sdk_data.bpSentNot) __GXSendFlushPrim();
    current().call_list(list, bytes);
}
void GXSetMisc(GXMiscToken token, u32 value) {
    if (!galaxy_gx_sdk_guard()) return;
    switch (token) {
    case GX_MT_NULL: break;
    case GX_MT_XF_FLUSH:
        sdk_data.vNum = static_cast<u16>(value);
        sdk_data.vNumNot = !sdk_data.vNum;
        sdk_data.bpSentNot = 1;
        if (sdk_data.vNum) sdk_data.dirtyState |= 8;
        break;
    case GX_MT_DL_SAVE_CONTEXT:
        if (current().recording()) {
            current().fail(galaxy::gx::NativeError::unsupported_state); return;
        }
        sdk_data.dlSaveContext = value != 0;
        break;
    default: current().fail(galaxy::gx::NativeError::unsupported_state); break;
    }
}
GXDrawSyncCallback GXSetDrawSyncCallback(GXDrawSyncCallback callback) { return current().set_draw_sync_callback(callback); }
GXDrawDoneCallback GXSetDrawDoneCallback(GXDrawDoneCallback callback) { return current().set_draw_done_callback(callback); }
void GXSetDrawSync(u16 token) { sdk_data.bpSentNot = GX_FALSE; current().signal_draw_sync(token); }
void GXSetDrawDone() { current().signal_draw_done(); }
void GXDrawDone() { current().signal_draw_done(); }
void GXPixModeSync() { sdk_data.bpSentNot = GX_FALSE; current().wait_until_gpu_idle(); }
void GXTexModeSync() { sdk_data.bpSentNot = GX_FALSE; current().wait_until_gpu_idle(); }
GXBool GXGetCPUFifo(GXFifoObj*) { return GX_FALSE; }
void GXGetFifoPtrs(const GXFifoObj*, void**, void**) { throw std::logic_error("native renderer has no memory-mapped GPU FIFO"); }
void GXEnableBreakPt(void*) { throw std::logic_error("native renderer has no hardware FIFO breakpoints"); }
void GXDisableBreakPt() {}
void GXFlush(void) {
    if (!galaxy_gx_sdk_guard()) return;
    __GXSetDirtyState();
    for (unsigned i = 0; i < 8; ++i) galaxy_gx_write_u32(0);
    if (!current().recording()) current().finish();
}
}

extern "C" {
GXFifoObj* galaxy_gx_startup_fifo(void* data,u32 size) {
    return current().initialize_startup_fifo(data,size);
}
int galaxy_gx_startup_source(const void* data,u32 bytes) {
    try {return current().retain_startup_source(data,bytes);}
    catch(...) {current().fail(galaxy::gx::NativeError::processing_exception);return 0;}
}
void GXPokeAlphaMode(GXCompare function,u8 threshold) {
    if (!galaxy_gx_sdk_guard() || !galaxy_gx_state_check(static_cast<unsigned>(function)<=7)) return;
    current().set_poke_register(3,(static_cast<u16>(function)<<8)|threshold);
}
void GXPokeAlphaRead(GXAlphaReadMode mode) {
    if (!galaxy_gx_sdk_guard() || !galaxy_gx_state_check(static_cast<unsigned>(mode)<=2)) return;
    current().set_poke_register(4,static_cast<u16>(mode)|4);
}
void GXPokeAlphaUpdate(GXBool enabled) {
    if (!galaxy_gx_sdk_guard() || !galaxy_gx_state_check(enabled<=1)) return;
    u32 reg=current().poke_registers()[1];SC_PE_CMODE0_SET_ALPHA_MASK(reg,enabled);
    current().set_poke_register(1,reg);
}
void GXPokeColorUpdate(GXBool enabled) {
    if (!galaxy_gx_sdk_guard() || !galaxy_gx_state_check(enabled<=1)) return;
    u32 reg=current().poke_registers()[1];SC_PE_CMODE0_SET_COLOR_MASK(reg,enabled);
    current().set_poke_register(1,reg);
}
void GXPokeDither(GXBool enabled) {
    if (!galaxy_gx_sdk_guard() || !galaxy_gx_state_check(enabled<=1)) return;
    u32 reg=current().poke_registers()[1];SC_PE_CMODE0_SET_DITHER_ENABLE(reg,enabled);
    current().set_poke_register(1,reg);
}
void GXPokeBlendMode(GXBlendMode type,GXBlendFactor source,GXBlendFactor destination,GXLogicOp operation) {
    if (!galaxy_gx_sdk_guard() || !galaxy_gx_state_check(static_cast<unsigned>(type)<=3 &&
        static_cast<unsigned>(source)<=7 && static_cast<unsigned>(destination)<=7 && static_cast<unsigned>(operation)<=15)) return;
    u32 reg=current().poke_registers()[1];
    SC_PE_CMODE0_SET_BLEND_ENABLE(reg,type==GX_BM_BLEND||type==GX_BM_SUBTRACT);
    SC_PE_CMODE0_SET_BLENDOP(reg,type==GX_BM_SUBTRACT);SC_PE_CMODE0_SET_LOGICOP_ENABLE(reg,type==GX_BM_LOGIC);
    SC_PE_CMODE0_SET_LOGICOP(reg,operation);SC_PE_CMODE0_SET_SFACTOR(reg,source);SC_PE_CMODE0_SET_DFACTOR(reg,destination);
    current().set_poke_register(1,reg);
}
void GXPokeDstAlpha(GXBool enabled,u8 alpha) {
    if (!galaxy_gx_sdk_guard() || !galaxy_gx_state_check(enabled<=1)) return;
    current().set_poke_register(2,alpha|(static_cast<u16>(enabled)<<8));
}
void GXPokeZMode(GXBool enabled,GXCompare function,GXBool update) {
    if (!galaxy_gx_sdk_guard() || !galaxy_gx_state_check(enabled<=1 && update<=1 && static_cast<unsigned>(function)<=7)) return;
    current().set_poke_register(0,enabled|(static_cast<u16>(function)<<1)|(static_cast<u16>(update)<<4));
}
void GXSetGPMetric(GXPerf0 first,GXPerf1 second) {
    if (!galaxy_gx_sdk_guard()) return;
    if(first!=GX_PERF0_NONE||second!=GX_PERF1_NONE) {current().fail(galaxy::gx::NativeError::unsupported_state);return;}
    sdk_data.perf0=first;sdk_data.perf1=second;
}
void GXClearGPMetric() {
    if (!galaxy_gx_sdk_guard()) return;
    if(sdk_data.perf0!=GX_PERF0_NONE||sdk_data.perf1!=GX_PERF1_NONE)
        current().fail(galaxy::gx::NativeError::unsupported_state);
}
}
