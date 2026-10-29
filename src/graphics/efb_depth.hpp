#pragma once

#include <cstdint>

namespace galaxy::gx {
class EfbDepthBackend {
public:
    virtual ~EfbDepthBackend() = default;
    // Synchronous D24 read after prior draws; native EFB coordinates start at top-left.
    virtual std::uint32_t peek_depth(int x, int y) = 0;
    // Optional: retain the EFB depth as of all prior draws and return its index, so
    // draw-sync callbacks can run later against it. -1 keeps callbacks synchronous.
    virtual int snapshot_depth() { return -1; }
    // Any thread: peeks against the snapshot answer without waiting for queued GPU work.
    virtual bool depth_snapshot_ready(int) const { return true; }
    // Any thread, while the snapshot at index is retained: its D24 value at (x, y) once
    // ready, or false, leaving the read to peek_depth.
    virtual bool peek_depth_snapshot(int, int, int, std::uint32_t&) const { return false; }
    // Directs later peek_depth calls to a retained snapshot; -1 restores the live EFB.
    virtual void select_depth_snapshot(int) {}
    // The snapshot at index may be reused; other retained snapshots stay valid.
    virtual void release_depth_snapshot(int) {}
    // Every snapshot taken so far may be reused.
    virtual void release_depth_snapshots() {}
};
} // namespace galaxy::gx
