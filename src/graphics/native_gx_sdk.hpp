#pragma once

#include "graphics/gx_decoder.hpp"
#include "graphics/gpu_completion.hpp"
#include "graphics/efb_clear.hpp"
#include "graphics/efb_depth.hpp"
#include "graphics/display_copy.hpp"
#include "graphics/texture_copy.hpp"
#include <revolution/gx/GXManage.h>
#include <revolution/gx/GXFifo.h>

#include <memory>

namespace galaxy::gx {

enum class SourceEncoding { canonical_big_endian, native_u16, native_u32, native_f32 };
enum class NativeError {
    none, invalid_source, overlapping_source, source_limit, token_exhausted,
    missing_source, wrong_encoding, unsupported_state, recording_state,
    recording_overflow, reentrant_call, decoder_failure, processing_exception
};
struct NativeLimits {
    std::size_t max_sources = 4096;
    std::size_t max_source_bytes = 128 * 1024 * 1024;
    std::size_t max_recording_bytes = 16 * 1024 * 1024;
    // Exclusive end; configurable downward for exhaustion tests. Never reused.
    std::uint32_t token_end = 0x40000000;
    Limits decoder;
};
struct SourceRegistry;

class NativeSource {
public:
    NativeSource() = default;
    ~NativeSource();
    NativeSource(NativeSource&& other) noexcept;
    NativeSource& operator=(NativeSource&& other) noexcept;
    NativeSource(const NativeSource&) = delete;
    NativeSource& operator=(const NativeSource&) = delete;
    explicit operator bool() const { return token_ != 0; }
    std::uint32_t token() const { return token_; }
    void reset() noexcept;
private:
    friend class NativeGx;
    NativeSource(std::weak_ptr<SourceRegistry> registry, std::uint32_t token);
    std::weak_ptr<SourceRegistry> registry_;
    std::uint32_t token_ = 0;
};

// Register on the bound GX owner; the returned lease must expire before its bytes.
NativeSource register_bound_source(const void*, std::size_t, SourceEncoding);
NativeSource register_bound_texture_storage(void*, std::size_t);
std::shared_ptr<const NativeSource> share_bound_source(const void*, std::size_t, SourceEncoding);
FramebufferView bound_framebuffer(const void*);

class NativeGx final : public MemoryReader {
public:
    // Borrowed sink and optional GPU backends outlive this context.
    explicit NativeGx(CommandSink& sink, NativeLimits limits = {}, GpuCompletionBackend* completion = nullptr,
                      EfbClearBackend* clear = nullptr, DisplayCopyBackend* copy = nullptr, TextureCopyBackend* texture_copy = nullptr,
                      EfbDepthBackend* depth = nullptr);
    ~NativeGx();
    NativeGx(const NativeGx&) = delete;
    NativeGx& operator=(const NativeGx&) = delete;

    // Borrowed, stable allocation-scoped registrations. Owner retains the memory.
    // Overlapping ranges are rejected, including differing views of one struct.
    NativeSource register_source(const void* source, std::size_t bytes, SourceEncoding encoding);
    NativeSource register_texture_storage(void*, std::size_t);
    std::shared_ptr<const NativeSource> share_source(const void*, std::size_t, SourceEncoding);
    bool copy(std::uint32_t address, std::uint8_t* output, std::size_t bytes) override;
    ByteView view(std::uint32_t address, std::size_t bytes) override;
    MemoryArrayView array_view(std::uint32_t address) override;
    NativeError error() const;
    const Status& decoder_status() const;
    const State& state() const;
    bool finish();
    void clear_efb(int, int, int, int, std::array<std::uint8_t,4>);
    // Startup XFB storage remains live through context destruction. At most three buffers.
    void register_framebuffer(void*, std::size_t);
    FramebufferView framebuffer(const void*) const;
    void copy_display(void*, bool clear);
    void copy_texture(void*, bool clear);
    void peek_depth(std::uint16_t, std::uint16_t, std::uint32_t*);
    GXDrawSyncCallback set_draw_sync_callback(GXDrawSyncCallback);
    GXDrawDoneCallback set_draw_done_callback(GXDrawDoneCallback);
    void wait_until_gpu_idle();
    void signal_draw_sync(std::uint16_t token);
    void signal_draw_done();
    std::size_t source_count() const;
    std::size_t source_bytes() const;

    // SDK bridge operations; use the actual patched SDK headers at call sites.
    bool enter_sdk() noexcept;
    bool begin_resource_callback() noexcept;
    bool end_resource_callback() noexcept;
    std::uint32_t canonical_address(const void* source, std::size_t bytes) noexcept;
    void* canonical_pointer(std::uint32_t token, std::size_t bytes) noexcept;
    void write(ByteView bytes) noexcept;
    std::uint32_t array_address(unsigned attribute, const void* source) noexcept;
    void begin_list(void* destination, std::size_t capacity) noexcept;
    std::uint32_t end_list() noexcept;
    void call_list(const void* source, std::size_t bytes) noexcept;
    void fail(NativeError error) noexcept;
    bool recording() const;
    bool retain_startup_source(const void*, std::size_t);
    GXFifoObj* initialize_startup_fifo(void*, std::uint32_t);
    std::array<std::uint16_t, 5> poke_registers() const;
    void set_poke_register(unsigned, std::uint16_t);
private:
    friend class NativeGxBinding;
    // Reports unregistered writable ranges to the texture-copy backend.
    void release_writable();
    // Runs draw-sync callbacks deferred against depth snapshots, in token order.
    void run_deferred_syncs();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Exactly one binding in the process. SDK calls, source registration and callbacks
// stay on its thread. A worker may retire a lease before freeing its backing bytes.
// Unbound SDK writers are programming errors and terminate.
// Destroy the binding before its NativeGx. Call finish at submission boundaries.
class NativeGxBinding {
public:
    explicit NativeGxBinding(NativeGx& context);
    ~NativeGxBinding();
    NativeGxBinding(const NativeGxBinding&) = delete;
    NativeGxBinding& operator=(const NativeGxBinding&) = delete;
private:
    NativeGx& context_;
};

} // namespace galaxy::gx
