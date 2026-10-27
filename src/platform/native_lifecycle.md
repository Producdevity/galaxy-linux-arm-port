# Application lifecycle requests

NativeBoot owns reset/power callbacks on its application thread and clears them
at shutdown. The frontend feeds reset-button transitions and power events through
this interface; repeated held reset samples do not repeat its callback.

Console menu/restart/reboot/shutdown calls raise a nonallocating ApplicationExit
with the requested reason. The application owner must catch it while game arenas
remain live, quiesce consumers, release NativeBoot and then return to the firmware
launcher (or construct a fresh session for a supported application restart).
These functions never invoke host reboot, shutdown, brightness or volume commands.

Tests prove callback/exit-request contracts and repeated service lifetimes. The
SDL event route, running-game quiescence and normal frontend return still require
integration and device validation. Throwing an exit request alone is not proof of
an orderly complete-game exit.
