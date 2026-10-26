#pragma once

namespace galaxy::platform {
// Lifecycle owner calls this only after ARAM users have stopped.
void reset_aram_service() noexcept;
}
