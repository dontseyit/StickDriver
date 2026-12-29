# VIBRATION

VIBRATION shows how a surface vibrates, as a spectrum from 0 to 200 Hz. It is
in SHAKE. Press the stick against a printer frame, a motor mount, a fan shroud
or a bearing housing.

![The VIBRATION screen](../../../site/screens/vibration.svg)

## Readings

| Reading | Unit |
|---|---|
| The strongest frequency | Hz |
| Its amplitude | milli-g |
| The same frequency as a speed | rpm |
| The RMS of each axis, on the bottom line | milli-g |

A motor or a fan shakes once per turn, so the rpm figure is its speed.

## Buttons

| Press | What it does |
|---|---|
| A click | Picks the axis: Z, X, then Y. It starts on Z. |
| B click | Holds the peaks while you sweep. A second press returns to live. |

Changing the axis or the hold clears the held peaks.

## Status words

| Words | Meaning |
|---|---|
| `quiet` | The strongest peak is under 1 milli-g. |
| `at the limit` | The peak sits in the top tenth of the band. A higher frequency can fold down to there and look real. |
| `N Hz only` | The sensor gave a lower rate than asked, and the axis uses that rate. |

## Limits

- The stick samples at 400 Hz. The bins are 3.1 Hz wide, and the two lowest
  are ignored.
- The screen updates about twice a second, because drawing pauses while the
  stick samples.
- Hold the stick firmly against the work, or you measure your own hand.

