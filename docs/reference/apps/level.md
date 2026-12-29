# LEVEL

LEVEL measures tilt, the angle between two faces, and rotation.

![The LEVEL screen](../../../site/screens/level.svg)

## Screens

B cycles the three screens.

| Screen | Sensor | What it shows |
|---|---|---|
| LEVEL | Accelerometer | Tilt on two axes, total tilt, and slope in mm/m. |
| PROTRACTOR | Accelerometer | The angle between two faces, with its complement, supplement and miter. |
| ROTATION | Gyroscope | A signed turn about one axis. It counts full turns. |

![The PROTRACTOR screen](../../../site/screens/level-protractor.svg)
![The ROTATION screen](../../../site/screens/level-rotation.svg)

## Buttons

| Screen | A click | A hold |
|---|---|---|
| LEVEL | Zeroes to the surface the stick rests on. | Returns to gravity. |
| PROTRACTOR | Sets the reference face. Rotate the stick onto the second face and read the angle. With a reference set, A freezes the reading. | Clears the reference. |
| ROTATION | Zeroes the reading. | Measures the gyroscope's zero again. |

A and B together open the menu.

## Menu

| Row | Values | What it does |
|---|---|---|
| Hold | on, off | Freezes the reading. |
| Tone | off, low, medium, high | Plays a pitch that rises as you near level. |
| Tone tracks | total tilt, left-right (signed), up-down (signed) | Selects the tilt the tone follows. |
| Damping | Fast, Normal, Heavy | Selects how hard the reading is smoothed. |
| Rotation axis | auto, vertical, short axis, long axis, through screen | Selects the axis ROTATION measures about. *auto* locks onto the axis of the first real motion. |
| Reversal zero | | Starts the two-pose calibration. |
| Flip axis calibration | | Starts the six-pose calibration. |
| Vial range | ±5°, ±15°, ±45° | Sets the full scale of the bubble and of the tone. |
| Clear calibration | | Returns to the factory readings. |

[How to calibrate the level](../../how-to/calibrate-the-level.md) gives the
steps for both calibrations.

## Status words

| Word | Screen | Meaning |
|---|---|---|
| `STABLE` | LEVEL | The reading is steady. Two decimals show only while it is lit. |
| `MOVING` | LEVEL | The stick is accelerating, so the reading is not trusted. |
| `UNCAL` | LEVEL, PROTRACTOR | Neither calibration is stored. |
| `NO REFERENCE` | PROTRACTOR | No first face is set. Press A on it. |
| `HOLD STILL` | ROTATION | The gyroscope's zero is being measured. It takes about a second. |
| `+/-` | ROTATION | The error bound of the turn shown. |
| `gravity cannot see this rotation` | ROTATION | The turn is about the vertical, so the accelerometer cannot confirm it. |

When the axis is horizontal, the ROTATION footer also shows the same turn as
gravity measured it. The two figures agree within a degree or two.

## Damping

| Preset | Settles in | Wander at 20 mg of vibration | Use it for |
|---|---|---|---|
| Fast | 1.3 s | 0.007° | Chasing an adjustment. |
| Normal (default) | 2.8 s | 0.003° | General use. |
| Heavy | 5.9 s | 0.001° | Checking a still surface. |

"Settles in" is the time to come within 1 % of a 5° step. Wander is what
sustained, zero-mean vibration leaves in the reading.

## Tone

| Property | Value |
|---|---|
| Pitch | 1 kHz at full scale, rising to 2.6 kHz on target. |
| Step | About 2.9 semitones for each halving of the error. |
| Pulse rate | Quickens as the error shrinks, then becomes one unbroken tone inside tolerance. |
| Direction | One beep or two, when *Tone tracks* is set to a signed axis. |
| Volume | low, medium and high are 30, 60 and 100 % of the volume ceiling. |

The tone is silent while the reading shows `MOVING`, is on hold or is being
calibrated. On PROTRACTOR it guides you back to the stored reference.

## Limits

- The level reads to about 0.1° after *Reversal zero*.
- PROTRACTOR reads 0 to 180° and is unsigned. Its result does not depend on the
  axis you rotate about.
- LEVEL and PROTRACTOR cannot show a turn about the vertical. Use ROTATION.
- ROTATION drifts with the time spent moving. It does not drift while the stick
  is still.

## Stored data

LEVEL keeps both calibrations, the damping, the tone, the tilt the tone tracks
and the vial range. They survive a restart and a battery pull.

