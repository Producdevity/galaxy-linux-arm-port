#pragma once

#include "setup/embedded_contract.hpp"
#include "setup/wia.hpp"

#include <functional>
#include <iterator>
#include <map>
#include <string>

namespace galaxy::setup {

// Lowercase SHA-1 by path relative to gamedata ("sys/fst.bin", "files/...").
using Manifest = std::map<std::string, std::string>;
Manifest parse_manifest(const std::string& text);

// The one .rvz or .wia image in directory. The errors name the folder and what is in it, since
// a port can have this folder on more than one card.
std::string find_disc_image(const std::string& directory);

// Index into WiaImage::partitions() of the disc's DATA partition (type 0).
std::size_t data_partition(WiaImage&);

struct PreparedGame {
    const char* id = nullptr;
    std::uint64_t files = 0, bytes = 0;
};
using Progress = std::function<void(std::uint64_t done, std::uint64_t total)>;
// Writes work/gamedata/{sys/fst.bin,files/...} and work/embedded/ for a supported
// disc, known by its main.dol. work must not exist. A manifest, when given, must
// cover exactly the written gamedata files of a disc that has one.
PreparedGame prepare_game(WiaImage&, const std::string& work, const Manifest*, const Progress&,
                          const SupportedDisc* discs = supported_discs, std::size_t disc_count = std::size(supported_discs));

// The text of gamedata/.prepared for a disc, which the launcher also checks.
std::string prepared_marker(const char* id);
bool valid_prepared_marker(const std::string& text);

} // namespace galaxy::setup
