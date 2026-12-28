// -----------------------------------------------------------------------------
//  PORT lists the expansion port tools. See apps/FolderApp.h.
//
//  BUS and SENSORS both read the port's four wires as an I2C bus.
//
//  The folder declares no Cap::PortA. The port's red wire is the EXT_5V rail,
//  and the tool that opens turns it on.
// -----------------------------------------------------------------------------
#include "apps/FolderApp.h"

namespace sd {
inline constexpr AppInfo kPortFolder{
    .id       = "port",
    .title    = "PORT",
    .subtitle = "expansion port tools",
    .group    = "PORT",
    .order    = 130,
    .needs    = caps(Cap::Display),
    .rotation = 1,
    .tickHz   = 20,
    .drawHz   = 20,
    .cpuMhz   = 160,
    .accent   = ui::theme::kCyan,
    .what     = "The expansion port tools, in one list. Each is still a tool of its own, with its own page here.",
    .how      = "B moves the cursor, A opens.",
    .care     = "Hold B in a tool comes back here, not home. A+B goes all the way to the launcher.",
};

using PortApp = FolderApp<kPortFolder>;

SD_REGISTER_APP(PortApp, kPortFolder)

}  // namespace sd
