#pragma once

#include "graphics/gx_draw.hpp"
#include "graphics/gpu_completion.hpp"
#include "graphics/efb_clear.hpp"
#include "graphics/efb_peek.hpp"
#include "graphics/efb_bloom.hpp"
#include "graphics/display_copy.hpp"
#include "graphics/texture_copy.hpp"
#include "graphics/gles_direct.hpp"

#include <functional>

namespace galaxy::gx {

struct GlesLimits {
    // The shape the VI output is presented in: 4:3, the game's 16:9, or wider than 4:3 for the
    // port's widened view (native_system.hpp).
    int aspect_width = 4, aspect_height = 3;
    std::size_t texture_bytes = 32 * 1024 * 1024;
    std::size_t programs = 128;
    std::size_t textures = 128;
    VertexCacheLimits geometry;
    GlesDirectLimits direct;
};
struct GlesStats {
    std::uint64_t draws = 0, submissions = 0, shader_compiles = 0, texture_uploads = 0;
    std::size_t texture_bytes = 0;
    std::uint64_t display_copies = 0, texture_copies = 0, presentations = 0, format_conversions = 0, late_depth_snapshots = 0, blooms = 0;
    // EFB peeks, those against the live EFB or waiting for a snapshot (both wait for
    // queued GL work), and snapshot requests refused for want of a slot.
    std::uint64_t peeks = 0, live_peeks = 0, peek_waits = 0, refused_snapshots = 0;
    TextureCacheStats capture_cache;
    VertexCacheStats geometry_cache;
    GlesDirectStats direct;
};
// Requires a current GLES3.1 context owned by the constructing thread, kept
// alive through destruction. SDL window/events/swap belong to the frontend.
// Owns a640x456 EFB; present copies it to the requested drawable. This initial
// draw sink admits plan_gles_draw's explicit domain. Native MainLoop clears
// use a separate validated operation. Native display copies and VI presentation
// admit the explicit domains documented in display_copy.md and texture_copy.md.
// This does not establish original-GX numerical precision. Transfer state and
// sampler bindings are set explicitly. A failure after GL mutation latches:
// only stats and destruction remain available, since driver state cannot be
// rolled back reliably. Unsupported packet validation precedes GL mutation.
class GlesRenderer : public GpuCompletionBackend, public EfbClearBackend, public DisplayCopyBackend, public TextureCopyBackend, public EfbPeekBackend,
                     public EfbBloomBackend {
public:
    explicit GlesRenderer(GlesLimits = {});
    ~GlesRenderer();
    GlesRenderer(const GlesRenderer&) = delete;
    GlesRenderer& operator=(const GlesRenderer&) = delete;
    void clear(std::array<std::uint8_t, 3> color);
    void draw(const DrawPacket&);
    // Synchronous, ordered submission of at most 4096 owned snapshots. Validates
    // the entire batch before GL mutation; only fully compatible neighbors merge.
    void draw_batch(const DrawPacket*, std::size_t count);
    void draw(const State&, const Draw&, MemoryReader&, TextureCmprModel = TextureCmprModel::reject_unverified);
    // Direct path (gles_direct.hpp): reads all draw inputs before returning and defers
    // GL submission until the next EFB access, presentation or idle boundary.
    void draw_direct(const State&, const Draw&, MemoryReader&, TextureCmprModel = TextureCmprModel::reject_unverified);
    void clear_efb(const EfbClear&) override;
    std::uint32_t peek_depth(int x, int y) override;
    std::uint32_t peek_color(int x, int y) override;
    // With the direct path active, draw-sync callbacks are deferred against snapshots
    // of the EFB's packed D24 depth and colour; otherwise snapshot_efb declines.
    int snapshot_efb() override;
    bool snapshot_ready(int) const override;
    bool peek_depth_snapshot(int index, int x, int y, std::uint32_t& value) const override;
    bool peek_color_snapshot(int index, int x, int y, std::uint32_t& value) const override;
    void select_snapshot(int) override;
    void release_snapshot(int) override;
    // Moves ownership to the calling thread, which must have the GL context current.
    void adopt_thread();
    // Direct path: GL work moves to a submission thread that runs it in call order,
    // while the owner thread keeps recording draws. release() runs here first; bind()
    // and unbind() make the context current on, and release it from, that thread.
    // Presentation then calls the swap function there. stop_submission() submits
    // pending draws and joins; the owner must rebind the context afterwards.
    void start_submission(std::function<void()> release, std::function<void()> bind, std::function<void()> unbind);
    void stop_submission();
    void set_swap(std::function<void()>);
    void release_snapshots() override;
    void present(int drawable_width, int drawable_height);
    void copy_display(const DisplayCopy&, std::uint8_t*, std::size_t) override;
    void copy_texture(const TextureCopy&, std::uint8_t*, std::size_t) override;
    // With the direct path active, copies stay GPU-resident (gles_direct.hpp),
    // display copies are presented from the GPU without writing XFB memory, and
    // wait_until_idle only submits pending draws: no CPU-visible GX result is
    // pending, and presentation waits for the previous frame.
    void copy_texture_resident(const TextureCopy&, std::uint8_t*, std::size_t, std::uint32_t token) override;
    void release_resident(std::uint32_t token, std::size_t bytes) override;
    // With the direct path active, XFBs change only through display copies, so a
    // retrace showing the same XFB and extent as the last presentation returns false
    // without presenting or swapping; the previous image stays on screen.
    bool present_framebuffer(const FramebufferView&, int drawable_width, int drawable_height, bool black = false);
    void wait_until_idle() override;
    // Swaps the EFB colour for a cleared spare and back, so only the 160x114 and
    // 80x57 levels and one additive full-screen pass are drawn. Fast-shading
    // approximation: copies keep 8-bit channels and the 80x57 level samples the
    // 160x114 one directly instead of its box-filtered half.
    void begin_bloom() override;
    void end_bloom(const EfbBloom&) override;
    // RGBA8 rows from the lower-left, for bounded development validation.
    std::vector<std::uint8_t> readback();
    GlesStats stats() const;
    // Direct path: see GlesDirect::program_builder and build_programs_in_background. Owner
    // thread; starts the direct path, and so its program builder, if no draw has yet.
    GlesProgramBuilderStats program_builder();
    void build_programs_in_background();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace galaxy::gx
