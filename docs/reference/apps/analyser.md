# ANALYSER

ANALYSER is a sound analyser for the built-in microphone. It is in AUDIO.

![The spectrum view](../../../site/screens/analyser.svg)
![The waterfall view](../../../site/screens/analyser-waterfall.svg)
![The level view](../../../site/screens/analyser-level.svg)

## Views

B cycles three views.

| View | What it shows |
|---|---|
| Spectrum | Level against frequency from 40 Hz to 8 kHz, on a logarithmic axis. It names the peak frequency and marks the peak holds with dots. |
| Waterfall | The spectrum over time. |
| Level | The sound level in dB with its peak and minimum, the raw sample peak and clipping. |

The Level view shows raw sample counts, as `raw peak N / 32767`. A quiet room
and a dead microphone therefore look different.

![The level view while clipping](../../../site/screens/analyser-clip.svg)

## Buttons

| Screen | Press | What it does |
|---|---|---|
| Views | A click | Resets the peak holds. |
| Views | A hold | Switches between A and Z weighting. |
| Views | A and B together | Opens the calibration dial. |
| Dial | A click | Raises the number by one. Holding repeats. |
| Dial | B click | Lowers the number by one. Holding repeats. |
| Dial | A and B together | Applies the number and returns to the Level view. |
| Dial | B hold | Leaves without applying. |

![The calibration dial](../../../site/screens/analyser-cal.svg)

The dial runs from 0 to 140.

## Status words

| Word | Meaning |
|---|---|
| `approx`, and `~` before a level | The level is not calibrated. |
| `dBA`, `dBZ` | The weighting in use. |
| `CLIPPING` | The raw peak reached 32000 counts. |

## Limits

- An uncalibrated level uses an offset of 95 dB and is good to about ±10 dB.

## Stored data

ANALYSER keeps the weighting and the last dial value. A weighting is the
default. The microphone offset is kept by [CALIBRATION](calibration.md).

[How to calibrate the microphone](../../how-to/calibrate-the-microphone.md)
gives the steps.

