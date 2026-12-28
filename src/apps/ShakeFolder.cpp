// -----------------------------------------------------------------------------
//  SHAKE lists the accelerometer instruments. See apps/FolderApp.h.
//
//  LEVEL stays in the launcher, because it is opened most.
// -----------------------------------------------------------------------------
#include "apps/FolderApp.h"

namespace sd {
inline constexpr AppInfo kShakeFolder{
    .id       = "shake",
    .title    = "SHAKE",
    .subtitle = "accelerometer tools",
    .group    = "MEASURE",
    .order    = 100,
    .needs    = caps(Cap::Display),
    .rotation = 1,
    .tickHz   = 20,
    .drawHz   = 20,
    .cpuMhz   = 160,
    .accent   = ui::theme::kAccent,
    .what     = "The accelerometer instruments, in one list. Each is still a tool of its own, with its own page here.",
    .how      = "B moves the cursor, A opens.",
    .care     = "Hold B in a tool comes back here, not home. A+B goes all the way to the launcher.",
};

using ShakeApp = FolderApp<kShakeFolder>;

SD_REGISTER_APP(ShakeApp, kShakeFolder)

}  // namespace sd
