# CALIBRATION

CALIBRATION holds the constants the stick cannot measure by itself. Today that
is the microphone offset, which turns the microphone's level into dB SPL. It
also holds a speaker test.

To open it, select its row on the SETTINGS page of [SYSTEM](system.md) and hold
A. Hold B to return to that row.

![The CALIBRATION list](../../../site/screens/calibration.svg)

## Buttons

| Screen | Press | What it does |
|---|---|---|
| List | B click | Moves to the next row. |
| List | A click | Opens the row. |
| microphone | A click | Raises the number. |
| microphone | B click | Lowers the number. |
| microphone | A and B together | Applies the number. |
| microphone | A hold | Returns the offset to its assumed value. |
| speaker | B click | Moves down its rows. |
| speaker | A click | Changes the selected row. |

## Microphone offset

| Property | Value |
|---|---|
| Assumed value | 95 dB |
| Range | 40 to 140 dB |
| Dial | 0 to 140 |

The row reads `assumed` until you measure the offset, and `measured` after. The
microphone page shows the level the stick hears and the number you dial.

![The microphone page: the stick hears 62 and the meter says 58](../../../site/screens/calibration-mic.svg)

The dial in [ANALYSER](analyser.md) sets the same offset, and the value applied
last is the one in use.
[How to calibrate the microphone](../../how-to/calibrate-the-microphone.md)
gives the steps.

## Speaker test

The speaker test helps to trace a noise.

![The speaker test, playing a 4000 Hz tone](../../../site/screens/calibration-speaker.svg)

| Row | Values | Default |
|---|---|---|
| `speaker` | `ON`, `off` | |
| `volume` | 16 to 176 of 180, in steps of 16 | 112 |
| `playing` | `silence`, `tone`, `beeps` | |
| `pitch` | 250, 1000, 2000, 4000 or 7000 Hz | 4000 Hz |
| `quiet test` | Freezes the display for 3 s | |

A noise that stops during the *quiet test* comes from the display.

