#pragma once
namespace galaxy::platform {
// The directory must exist and belong to the application.
void start_native_nand(const char* directory);
void stop_native_nand() noexcept;
}
