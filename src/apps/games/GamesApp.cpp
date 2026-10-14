// -----------------------------------------------------------------------------
//  GAMES: a folder that lists the games. See apps/FolderApp.h for how a folder
//  works.
// -----------------------------------------------------------------------------
#include "apps/FolderApp.h"

namespace sd {
inline constexpr AppInfo kGamesFolder{
    .id       = "games",
    .title    = "GAMES",
    .subtitle = "tiny little games",
    .group    = "PLAY",
    .order    = 50,
    .needs    = caps(Cap::Display),
    // Landscape like the games, so returning from a game does not rotate the
    // panel.
    .rotation = 1,
    .tickHz   = 20,
    .drawHz   = 20,
    // A list needs little CPU, so 160 MHz is enough.
    .cpuMhz   = 160,
    .accent   = ui::theme::kOk,
    .what     = "The list of games. Each is still an app of its own.",
    .how      = "B to move the cursor, A to open.",
    .care     = "Hold B to go back to the list. A+B goes all the way to the launcher.",
};

using GamesApp = FolderApp<kGamesFolder>;

SD_REGISTER_APP(GamesApp, kGamesFolder)

}  // namespace sd
