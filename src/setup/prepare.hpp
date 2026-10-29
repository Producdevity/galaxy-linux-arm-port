#pragma once

#include "setup/wia.hpp"

#include <functional>
#include <map>
#include <string>

namespace galaxy::setup {

// Lowercase SHA-1 by path relative to gamedata ("sys/fst.bin", "files/...").
using Manifest = std::map<std::string, std::string>;
Manifest parse_manifest(const std::string& text);

// Index into WiaImage::partitions() of the disc's DATA partition (type 0).
std::size_t data_partition(WiaImage&);

struct PreparedGame {
    std::uint64_t files = 0, bytes = 0;
};
using Progress = std::function<void(std::uint64_t done, std::uint64_t total)>;
// Writes work/gamedata/{sys/fst.bin,files/...} and work/embedded/ for the pinned
// RMGE01 revision 0 disc. work must not exist. A manifest, when given, must
// cover exactly the written gamedata files.
PreparedGame prepare_game(WiaImage&, const std::string& work, const Manifest*, const Progress&);

} // namespace galaxy::setup
