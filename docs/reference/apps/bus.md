# BUS

BUS scans PORT.A, the four-pin Grove socket, as an I2C bus. It is in PORT. BUS
only reads: it never writes to a device.

The stick supplies 5 V on the socket while BUS is open. Never connect a unit
that feeds 5 V into it.

![The BUS screen](../../../site/screens/bus.svg)

## List

BUS scans addresses `0x08` to `0x77`, about once a second. It lists up to 16
devices.

| A row shows | Meaning |
|---|---|
| The address and several names | The parts that commonly use that address. The names are guesses. |
| One name and `confirmed` | The part's ID register identified it, and [SENSORS](sensors.md) can read it. |
| One name and `no driver` | The part's ID register identified it, and SENSORS cannot read it. |
| `unlisted` | BUS knows no part at that address. |

## Buttons

| Screen | Press | What it does |
|---|---|---|
| List | A click | Moves the cursor. |
| List | B click | Reads the registers of that device. |
| Registers | A click | Turns the four pages. |
| Registers | B click | Reads the registers again. |
| Registers | B hold | Returns to the list. |
| Menu | A click | Moves the cursor. |
| Menu | B click | Selects the row. |

A and B together open and close the menu.

## Register view

![The registers of a QMP6988](../../../site/screens/bus-registers.svg)

A page holds 64 registers, and the view refreshes every half second. `--` marks
a register that did not answer. A device with no register map shows
`no register map` and eight raw bytes.

## When nothing answers

The top line gives the reason.

![BUS with nothing plugged in](../../../site/screens/bus-empty.svg)

| Top line | What to do |
|---|---|
| `no pull-ups - port is empty` | Check that the plug is seated. |
| `wired, nothing answering` | Try the other clock speed. |
| `HELD LOW` | Choose *Free a stuck bus* in the menu. |

## Menu

| Row | What it does |
|---|---|
| Bus | Switches between PORT.A and the stick's internal bus. The IMU at `0x68` and the power chip at `0x6E` always answer there. |
| Clock | Sets the clock to 100 or 400 kHz. The default is 100 kHz. |
| Check wiring | Measures the idle lines again. |
| Free a stuck bus | Sends up to nine clocks and a stop. It answers `bus released` or `line still low`. It works on PORT.A only. |

## Parts it can name

BUS reads the ID register of these parts and shows the one name that matches,
with `no driver`. A part that SENSORS reads, such as the QMP6988, shows
`confirmed`.

| Part | Address | ID register | Value |
|---|---|---|---|
| BME280 | `0x76`, `0x77` | `0xD0` | `0x60` |
| BMP280 | `0x76`, `0x77` | `0xD0` | `0x58` |
| BMP388 | `0x76`, `0x77` | `0x00` | `0x50` |
| BMP390 | `0x76`, `0x77` | `0x00` | `0x60` |
| BMI270 | `0x68`, `0x69` | `0x00` | `0x24` |
| MPU6886 | `0x68`, `0x69` | `0x75` | `0x19` |
| MPU6050 | `0x68`, `0x69` | `0x75` | `0x68` |
| MPU9250 | `0x68`, `0x69` | `0x75` | `0x71` |
| SH200Q | `0x6C` | `0x30` | `0x18` |
| BMM150 | `0x10` | `0x40` | `0x32` |
| AK8963 | `0x0C` | `0x00` | `0x48` |
| VL53L0X | `0x29` | `0xC0` | `0xEE` |
| MAX30102 | `0x57` | `0xFF` | `0x15` |

`src/sensors/KnownChips.cpp` holds the table and names the source of each row.

