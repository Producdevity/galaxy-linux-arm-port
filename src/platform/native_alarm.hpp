#pragma once
#include <revolution/os/OSAlarm.h>

namespace galaxy::platform {
// Start after the native clock; stop after alarm producers, outside interrupt and scheduler scopes.
// Alarm storage lives until cancel or stop.
// Callbacks run one at a time with scheduling disabled and a null OSContext. They must not block or
// call GLES; cancel, rearm and user-data calls are allowed.
void start_native_alarms();
void stop_native_alarms();
class ScopedAlarm {
public:
    ScopedAlarm(OSTime delay, OSAlarmHandler callback);
    ~ScopedAlarm();
    ScopedAlarm(const ScopedAlarm&) = delete;
    ScopedAlarm& operator=(const ScopedAlarm&) = delete;

private:
    OSAlarm alarm_{};
};
} // namespace galaxy::platform
