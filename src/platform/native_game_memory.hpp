#pragma once

#include <cstddef>
#include <cstdint>

class JKRExpHeap;

namespace galaxy::platform {
// Caller-owned, disjoint storage. Configure before boot; release after all heap users.
bool configure_game_arenas(void* primary, std::size_t primary_size,
                           void* secondary, std::size_t secondary_size) noexcept;
bool release_game_arenas() noexcept;
// Creates the primary root heap and returns the secondary root, which the game keeps as its
// graphics root (HeapMemoryWatcher::sRootHeapGDDR3, Petari patch 0049).
JKRExpHeap* create_game_root_heaps();

// Archive members are copied out of their cached archive on first use
// (native_archive.md), so the console's scene file cache holds about half as
// much here. The secondary arena grows with it to keep the scene heap's share.
constexpr std::uint32_t console_file_cache_bytes = 0x1040400;
constexpr std::uint32_t native_file_cache_bytes = 2 * console_file_cache_bytes;

constexpr std::size_t native_primary_arena_bytes = 48u * 1024u * 1024u;
constexpr std::size_t native_secondary_arena_bytes =
    96u * 1024u * 1024u + (native_file_cache_bytes - console_file_cache_bytes);
constexpr std::uint32_t native_stationed_primary_bytes = 18u * 1024u * 1024u;
constexpr std::uint32_t native_stationed_secondary_bytes = 40u * 1024u * 1024u;
constexpr std::uint32_t native_player_heap_bytes = 10u * 1024u * 1024u;

// Native audio objects and resource metadata share a finite primary-arena budget.
constexpr std::uint32_t native_audio_heap_bytes = 3u * 1024u * 1024u;

// ARAM addresses remain offsets; the reserved range includes the SDK's prefix.
constexpr std::uint32_t aram_prefix = 0x4000;
constexpr std::uint32_t audio_aram_bytes = 0xe00000;
constexpr std::uint32_t reserved_aram_bytes = aram_prefix + audio_aram_bytes;
}
