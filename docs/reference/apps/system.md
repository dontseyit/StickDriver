# SYSTEM

SYSTEM shows the state of the board and holds the stick's settings.

![The VITALS page](../../../site/screens/system.svg)
![The THERMAL page](../../../site/screens/system-thermal.svg)
![The SCREEN page](../../../site/screens/system-screen.svg)

## Pages

B cycles four pages.

| Page | What it holds | A click | A hold |
|---|---|---|---|
| VITALS | Memory, battery, IMU rate, board name, firmware version and uptime. | Plays a test beep. | |
| THERMAL | The chip temperatures and the heat the board made itself. | | Forgets the learned warm-up. |
| SCREEN | The brightness and the dim and sleep times. | Moves the cursor. | Changes the row. |
| SETTINGS | Library Mode, and the row that opens [CALIBRATION](calibration.md). | Moves the cursor. | Changes or opens the row. |

VITALS also shows the CPU clock, the flash size with the share of the settings
storage in use, the 5 V input and the state of the audio amplifier.

## THERMAL

THERMAL shows chip temperatures. The board has no sensor for the air, and a
chip always reads warmer than the room.

| Line | Meaning |
|---|---|
| `SoC`, `IMU` | The temperature of each chip, or `no answer`. |
| `PMIC` | The power chip's raw reading in mV. It is not a temperature. |
| `SELF-HEAT` | How far the chips have climbed above their cold-start reading. |
| `measured on a cold start` | The warm-up figure was learned on this stick. |
| `assumed - no cold start yet` | The warm-up figure is the default. |
| `off at 90 C` | The stick switches itself off when a chip reaches 90 °C. |

## SCREEN settings

| Row | Values | Default |
|---|---|---|
| brightness | 20 to 100 % in five steps | 40 % |
| dim after | 10, 30 or 60 s | 30 s |
| sleep after | 30 s, 1 min, 2 min, 15 min or never | 2 min |
| dim by | 10, 50 or 80 % of the brightness | 80 % |

A panel set to never sleep drains the battery faster. If *sleep after* is no
later than *dim after*, the panel goes dark without dimming first.

## Library Mode

Library Mode switches off every sound in every app. It stays on across a
restart. The status bar shows a `LIB` tag while it is on.

![The SETTINGS page with Library Mode on](../../../site/screens/system-settings.svg)

