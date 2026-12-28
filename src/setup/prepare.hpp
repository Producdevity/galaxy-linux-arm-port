#pragma once

#include "setup/embedded_contract.hpp"
#include "starlet/disc/install.hpp"

#include <iterator>

namespace galaxy::setup {

// A Wii disc as ISO keeps its game partition encrypted.
constexpr unsigned image_formats = starlet::disc::formats::rvz | starlet::disc::formats::wia;

starlet::disc::Game supported_game(const starlet::disc::Manifest* manifest,
                                   const SupportedDisc* discs = supported_discs,
                                   std::size_t count = std::size(supported_discs));

// discs must be the table given to supported_game().
starlet::disc::SetupOptions setup_options(const SupportedDisc* discs = supported_discs,
                                          std::size_t count = std::size(supported_discs));

} // namespace galaxy::setup
