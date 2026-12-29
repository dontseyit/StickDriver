# SENSORS

SENSORS reads the units plugged into PORT.A, the four-pin Grove socket. It
shows one page of readings for each part it can read, up to six pages. It is in
PORT.

The stick supplies 5 V on the socket while SENSORS is open. Never connect a
unit that feeds 5 V into it.

![The SHT3x page of an ENV III unit](../../../site/screens/sensors.svg)
![The QMP6988 page of the same unit](../../../site/screens/sensors-qmp6988.svg)

## Supported parts

| Part | M5Stack unit | Address | Readings | Updates every |
|---|---|---|---|---|
| SHT3x | ENV III | `0x44`, `0x45` | Temperature in °C and humidity in %. | 0.5 s |
| QMP6988 | ENV III | `0x70`, `0x56` | Pressure in hPa, chip temperature in °C and altitude in m. | 0.5 s |
| Ultrasonic (RCWL-9620) | Ultrasonic I2C | `0x57` | Distance up to 4500 mm. | 0.25 s |

## Buttons

| Press | What it does |
|---|---|
| A click | Shows the next part. |
| B click | Scans again. |

## Status words

The top line of a page says how SENSORS knows the part.

| Word | Meaning |
|---|---|
| `confirmed` | The part's ID register matched. |
| `by address` | Only the address matched, so another part on that address is read as this one. |
| `---` | The last reading failed its check or was out of range. |
| `LOOKING FOR SENSORS` | A scan is running. |
| `NO SENSORS` | No supported part answered. [BUS](bus.md) shows what is on the socket. |

The QMP6988 is confirmed by its ID register (`0xD1` reads `0x5C`). The SHT3x
and the Ultrasonic unit have no ID register and are known by address. The SHT3x
checks a CRC on each transfer.

## Limits

- Pressure shows `---` outside 300 to 1300 hPa.
- Altitude assumes 1013.25 hPa at sea level. Use it for a change in height,
  not for a height.
- The QMP6988 temperature is the chip's own. It reads a degree or two above the
  air.
- SENSORS always scans PORT.A, even when BUS is set to the internal bus.

[How to add a sensor](../../how-to/add-a-sensor.md) covers a part that is not
in the table.

