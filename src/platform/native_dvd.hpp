#pragma once

#include "platform/native_disc.hpp"

namespace galaxy::platform {

// Start and stop without callers active. The filesystem must outlive this service and all DVD
// handles.
void start_native_dvd(DiscFilesystem& filesystem);
void stop_native_dvd();

} // namespace galaxy::platform
