# SHOCK LOG

SHOCK LOG logs impacts, or sounds an alarm when the stick is moved. It is in
SHAKE. Use it in a parcel or on a drone to log shocks, and in a toolbox as an
alarm.

![SHOCK LOG armed in Shock mode](../../../site/screens/shock-log.svg)
![The tilt alarm, armed](../../../site/screens/shock-log-tilt.svg)

## Modes

| Mode | What it does |
|---|---|
| Shock | Logs each impact above the threshold: its time since arming, its peak g and its duration. |
| Tilt | Remembers how the stick rests when armed. A two-tone alarm sounds when the stick is tilted past the threshold or knocked, and stays on until you disarm. |

## Buttons

| Press | What it does |
|---|---|
| A click | Arms and disarms. |
| B click | Swaps the mode, while disarmed. |
| A and B together | Steps the threshold, while disarmed. |
| A hold | Clears the log, while disarmed. |

## Thresholds

| Mode | Steps | Default |
|---|---|---|
| Shock | 1.5, 2, 3 and 5 g | 2 g |
| Tilt | 5°, 10°, 20° and 45° | 10° |

## Status words

| Word | Meaning |
|---|---|
| `DROP` | The impact followed a free fall within the two seconds before it. |
| `>=8 g`, `CLIPPED` | The impact passed the sensor's range, so its peak is a lower bound. |

## Limits

- The sensor samples at 100 Hz and reads up to 8 g.
- An impact shorter than about 10 ms reads low.
- The log holds 24 impacts, and the screen lists the five latest.
- A tilt must last 250 ms to trip the alarm.
- The alarm makes no sound in [Library Mode](system.md#library-mode).

## Stored data

SHOCK LOG keeps the mode and both thresholds. The log is kept in memory only:
leaving the app or switching the stick off loses it, and arming in Shock mode
starts a new log.
