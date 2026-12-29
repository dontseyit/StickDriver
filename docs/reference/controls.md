# Controls

The buttons, the launcher, the screen and the power button work the same way in
every app.

## Buttons

A is the wide button below the screen. B is the button on the right side.

| Press | What it does |
|---|---|
| A click | The app's main action. |
| A hold | The app's second action. It repeats while you hold. |
| B click | The next item, mode or page. |
| B hold | Back. It works in every app. |
| A and B together | The app's menu. In an app with no menu, it returns to the launcher. |

The footer of each screen names what A and B do there.

## Launcher

![The launcher](../../site/screens/launcher.svg)

The launcher lists the apps. B moves the cursor on, a held A moves it back and
A opens an app.

Some launcher rows are folders that list other apps:

| Folder | Apps |
|---|---|
| GAMES | [DIVERS](apps/divers.md), [MINES](apps/mines.md), [PIX](apps/pix.md) |
| AUDIO | [ANALYSER](apps/analyser.md) |
| SHAKE | [SHOCK LOG](apps/shock-log.md), [VIBRATION](apps/vibration.md) |
| PORT | [BUS](apps/bus.md), [SENSORS](apps/sensors.md) |

![The GAMES folder](../../site/screens/games.svg)

Hold B inside one of their apps to return to the folder. Hold B again to reach
the launcher. A folder opens with its cursor on the app you used last.

## Status bar

The status bar shows the app's name, a short status tag and the battery level.
A `LIB` tag means [Library Mode](apps/system.md#library-mode) is on.

## Screen sleep

The panel dims after 30 seconds without a press and goes dark after two
minutes. Any press wakes it. A press that wakes a dark panel does nothing else,
so checking on a recording does not stop it.

The app keeps running while the panel is dark. The SCREEN page of
[SYSTEM](apps/system.md#screen-settings) sets the brightness and both times.

## Power button

The power button belongs to the power chip, and the firmware leaves it as
M5Stack ships it.

| Press | What it does |
|---|---|
| One click | Restarts the stick. |
| Double click | Switches it off. |

The firmware switches the stick off when a chip reaches 90 °C.

## HELP

![The HELP screen](../../site/screens/help.svg)

HELP has a page for each app: what it is, how to use it and what to watch for.
B opens the next page and A the one before. The first page is the button table.
