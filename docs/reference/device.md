# Device

The M5Stack StickS3: its parts, its pins, its quirks and its power chip.

## Board

| Part | Detail |
|---|---|
| SoC | ESP32-S3-PICO-1-N8R8, Xtensa 32-bit LX7 dual core, 240 MHz |
| Flash | 8 MB |
| PSRAM | 8 MB, octal |
| Display | 1.14" ST7789P3, 135×240 |
| Audio codec | ES8311, 24-bit, I2S |
| Microphone | MEMS, signal-to-noise ratio 65 dB |
| Speaker | AW8737 amplifier and an 8 Ω, 1 W 2011 cavity speaker |
| Battery | 250 mAh |
| IMU | BMI270 |
| Infrared | Transmitter and receiver |
| Expansion | Hat2 bus (2.54-16P) and HY2.0-4P (PORT.A) |

## Pin map

### LCD

| ST7789P3 | MOSI | SCK | RS | CS | RST | BL |
|---|---|---|---|---|---|---|
| ESP32-S3 | G39 | G40 | G45 | G41 | G21 | G38 |

### Internal I2C

| Signal | SCL | SDA |
|---|---|---|
| ESP32-S3 | G48 | G47 |

The bus carries the BMI270 at `0x68`, the M5PM1 at `0x6E` and the ES8311 at
`0x18`.

### Audio

| ES8311 | MCLK | DOUT | BCLK | LRCK | DIN |
|---|---|---|---|---|---|
| ESP32-S3 | G18 | G14 | G17 | G15 | G16 |

### Buttons

| Input | KEY1 | KEY2 |
|---|---|---|
| ESP32-S3 | G11 | G12 |

### Infrared

| Signal | IR_TX | IR_RX |
|---|---|---|
| ESP32-S3 | G46 | G42 |

### Hat2 bus (2.54-16P)

| Group | Pins |
|---|---|
| GPIO | G0, G1, G2, G3, G4, G5, G6, G7, G8, G43, G44 |
| Power | EXT_5V, 5VIN, 3V3, GND |

G1 to G8 are ADC1 channels 0 to 7. Use ADC1 for analog input, because ADC2
shares hardware with the radio and cannot be read while WiFi is up.

For input, use a Hat2 GPIO other than these:

| Pin | Already used as |
|---|---|
| G0 | Boot button, strapping pin |
| G3 | Strapping pin. It selects the JTAG source at reset. |
| G43 | Serial console TX (U0TXD) |
| G44 | Serial console RX (U0RXD) |

### PORT.A (HY2.0-4P)

| Wire | Black | Red | Yellow | White |
|---|---|---|---|---|
| Signal | GND | 5V | G9 (SDA) | G10 (SCL) |

## Quirks

### EXT_5V is off after boot

M5Unified disables `EXT_5V_EN` at init. This cuts power to the Grove port, the
Hat EXT_5V pin and the infrared transmitter and receiver, and switches them to
input mode. Infrared then works only with an external 5 V supply.

To re-enable the output:

```cpp
M5.Power.setExtOutput(true);   // EXT_5V OUTPUT
// M5.Power.setExtOutput(false);  // EXT_5V INPUT
```

In this firmware `ServiceHub` makes that call. An app declares `Cap::PortA` or
`Cap::Ir` and calls nothing itself.

### Infrared reception

- Receive and decode infrared with the ESP32 RMT peripheral. Decoding through
  plain GPIO is not supported.
- Turn the speaker amplifier off while receiving infrared, or reception fails.
  The official tutorial shows how.
- Point the transmitter and receiver at each other as directly as possible,
  and keep them at least 30 cm apart. At shorter distances reception can be
  unreliable.

### Speaker volume on battery

On battery power, with USB not connected, keep the speaker volume below 75 %.
A higher volume draws enough current to reboot the stick.

## Power management

The M5PM1 is the board's power chip (PMIC).

This section draws on these sources, read on 2026-09-11:
docs.m5stack.com/en/arduino/m5sticks3/m5pm1 and /battery, the M5PM1 Arduino
library 1.0.6 (github.com/m5stack/M5PM1, README_FUNCTION_EN.md), the M5PM1 Chip
User Manual v1.9
(m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1207/M5PM1_Datasheet_EN.pdf) and
M5Unified 0.2.21 `utility/power/M5PM1_Class.*`. Where they disagree, it follows
the manual.

### In this project

- The PMIC sits on I2C SDA 47 / SCL 48 at `0x6E`, at 100 kHz (400 kHz
  switchable). M5GFX owns that bus as `I2C_NUM_1` and already talks to the PMIC
  at init (probe, L3B on, `I2C_CFG = 0`).
- Talk to the PMIC through `m5gfx::i2c::*` on `I2C_NUM_1`, or through
  M5Unified's `M5PM1_Class` over `In_I2C`.
- Do not call `Wire`/`Wire1.begin(47, 48)` or the M5PM1 library's
  `begin(TwoWire*, ...)` / `begin(i2c_port_t, ...)`. A second driver on the
  same pins breaks both.
- From the M5PM1 library, use the `begin(m5::I2C_Class*, addr, speed)`
  overload, and include M5Unified before M5PM1.
- Firmware can leave the PMIC alone. Its watchdog is off by default, it needs
  no power-hold pin, L0, L1 and L2 are on at PMIC start, and M5GFX switches L3B
  on.
- A USB or 5VOUT reading under 4 V counts as absent.

### Power tree

L0 feeds each of L1 to L3B directly, so they switch independently.

| Level | Powers | Switched by | Default |
| --- | --- | --- | --- |
| L0 | the PMIC itself, from the battery | always on while the battery has charge | on |
| L1 | IMU (LDO 3V3) | `PWR_CFG` bit 2, `setLdoEnable()`; survives shutdown with `HOLD_CFG` bit 5 | on at PMIC start |
| L2 | ESP32-S3 in sleep (DCDC 3V3) | `PWR_CFG` bit 1 | on at PMIC start |
| L3A | ESP32-S3 active, Grove, Hat, IR transceiver, key pull-ups; EXT_5V through the boost | `PWR_CFG` bit 3 "5VIN/OUT" (`M5.Power.setExtOutput()`); survives shutdown with `HOLD_CFG` bit 6 | 5 V interface in INPUT mode; M5Unified leaves it off, so IR TX/RX need `setExtOutput(true)` |
| L3B | LCD and backlight, microphone, speaker | PMIC GPIO2 (PYG2) high | off until M5GFX or M5Unified init |
| speaker amp | AW8737 | PMIC GPIO3 (PYG3) high = on | M5Unified drives it low at begin; must be off while receiving IR |

The manual warns: "When configured as output mode, power input is only allowed
via USB or the top Hat2-Bus 5VIN. Do not supply power from other output
interfaces; otherwise, there is a risk of short circuit damage to the device."

### Power button

The side button is `PWR_BTN` on the PMIC, not an ESP32 GPIO.

- **Single click:** system reset through `BOOT_OUT`. Disable with
  `setSingleResetDisable(true)` ("high risk"). A single click then raises IRQ
  Status 3 bit 0.
- **Double click:** power off to L0. Disable with `setDoubleOffDisable(true)`
  ("high risk"). A double click then raises IRQ Status 3 bit 2.
- **Download mode:** `enterDownloadMode()` (`SYS_CMD`), lockable with
  `setDownloadLock(true)`. Entering it clears `HOLD_CFG`, stops the watchdog,
  I2C sleep and timer, and returns GPIOs and rails to defaults.
- **LED** (`PWR_CFG` bit 4, `setLedEnLevel()`): one flash on reset; 500 ms
  blink in download mode; 200 ms blink when button reset is disabled and a GPIO
  IRQ is enabled; 100 ms blink when double-click off is disabled and a GPIO IRQ
  is enabled.
- The sources give no press duration for power-on, so treat any "hold for N
  seconds" figure as unverified.

### Battery, charging, power source

- **M5Unified:** `M5.Power.getBatteryVoltage()` (mV), `getBatteryLevel()` (%),
  `isCharging()` (StickS3 reads PMIC GPIO0 = `CHG_STAT`, low = charging),
  `getVBUSVoltage()`. `M5PM1_Class` adds `setBatteryCharge()`,
  `setChargeCurrent(mA)`, `setChargeVoltage(mV)`, `getPowerSource()`,
  `get5VoutVoltage()`.
- **Registers**, 16-bit little-endian millivolts, 1:1 dividers: `VREF` 0x20,
  `VBAT` 0x22, `VIN` 0x24, `5VOUT` 0x26; raw ADC result 0x28 (12 bit),
  `ADC_CTRL` 0x2A. `readTemperature()` exists in the M5PM1 library.
- **`PWR_SRC` 0x04:** bit 0 5VIN valid, bit 1 5VINOUT valid (0 while the boost
  is on), bit 2 VBAT node valid. "Tracks the node voltage, not physical battery
  presence."
- **Charging** is enabled by default and "not affected by reset" (`PWR_CFG`
  bit 0). `BATT_LVP` 0x08 is the low-voltage protection threshold, default
  0x40; `setBatteryLvp()` in the M5PM1 library (units not stated in the
  extracted text).
- **Insertion IRQs:** battery insert/remove only fires while charging is
  disabled; 5VIN/OUT insert/remove only fires in INPUT mode.

### Shutdown, timer, wake

- **Shutdown:** `shutdown()` writes `SYS_CMD` 0x0C = 0xA1 and drops to L0.
  Rails and GPIOs whose `HOLD_CFG` (0x07) bit is set keep their state: bit 6
  5VIN/OUT, bit 5 LDO, bits 4:0 GPIO4..0 (`ldoSetPowerHold`,
  `boostSetPowerHold`, `gpioSetPowerHold`). Download mode and every reset clear
  `HOLD_CFG`.
- **Timer:** `timerSet(seconds, action)` with `STOP`, `FLAG`, `REBOOT`,
  `POWERON`, `POWEROFF`; `timerClear()`. POWERON also works from the
  powered-off state. Power-off clears the timer.
- **Wake sources** are flagged in `WAKE_SRC` 0x05 (clear with
  `clearWakeSource()`). GPIO wake: `gpioSetWakeEnable(pin, true)`,
  `gpioSetWakeEdge(pin, edge)`. GPIO0/GPIO2 are mutually exclusive as wake
  pins, and so are GPIO3/GPIO4.
- **Motion wake from shutdown:** keep the IMU alive, then shut down:
  `setLdoEnable(true); ldoSetPowerHold(true); setLedEnLevel(true); shutdown();`
  IMU INT1 on PYG4 wakes the PMIC.
- **Motion wake of a deep-sleeping ESP32:** PYG4 (IMU INT1 in) to PYG1 as IRQ
  output to ESP32 GPIO 13. Configure PYG4 input with pull-up, PYG1 output
  push-pull with `FUNC = IRQ`, unmask only the GPIO4 IRQ, then
  `esp_sleep_enable_ext0_wakeup(GPIO_NUM_13, 0); rtc_gpio_pullup_en(GPIO_NUM_13); esp_deep_sleep_start();`.
- **I2C idle sleep:** `I2C_CFG` 0x09 bits 3:0 `SLP_TO`, 0 = off
  (`setI2cSleepTime()`). The first transaction after sleep fails and wakes the
  chip, so retry it. Sleep has no effect while PWM is enabled or in download
  mode. M5GFX and M5Unified write `I2C_CFG = 0x00`.
- **Watchdog:** `WDT_CNT` 0x0A counts down in seconds, 0 = disabled (default
  since firmware 5). Feed it by writing 0xA5 to `WDT_KEY` 0x0B (`wdtSet`,
  `wdtFeed`).

### PMIC GPIOs (PYG0 to PYG4)

| Pin | Signal | Wired to | Alternate functions |
| --- | --- | --- | --- |
| PYG0 | `PYG0_CHG_STAT` | `CHG_STAT` input, low = charging | NeoPixel out; wake (exclusive with PYG2) |
| PYG1 | | IRQ output to ESP32 GPIO 13 | ADC1 |
| PYG2 | `PYG2_L3B_EN` | L3B enable (LCD, mic, speaker) | ADC2; wake (exclusive with PYG0) |
| PYG3 | `PYG3_SPK_Pulse` | speaker amp enable, AW8737 pulse | PWM0; wake (exclusive with PYG4) |
| PYG4 | `PYG4_IMU_INT` | IMU INT1 input | PWM1 |

GPIO registers: `MODE` 0x10, `OUT` 0x11, `IN` 0x12, `DRV` 0x13 (default 0x1F =
all open-drain; 0 = push-pull), `PUPD` 0x14/0x15, `FUNC` 0x16/0x17 (00 GPIO, 01
IRQ, 11 special). Outputs only take effect with `FUNC = 00`. Both PWM channels
share one frequency (0x34); the duty register is 0x30, 12 bit.

### Register map

| Register | Address | Notes |
| --- | --- | --- |
| `Device_ID` | 0x00 | Reads 0x50. |
| `Device_Model` | 0x01 | Reads 0x20. |
| `HW_REV` | 0x02 | |
| `SW_REV` | 0x03 | |
| `PWR_SRC` | 0x04 | |
| `WAKE_SRC` | 0x05 | |
| `PWR_CFG` | 0x06 | Default 0x17: LED, LDO, DCDC and charging on, 5 V interface as input. |
| `HOLD_CFG` | 0x07 | |
| `BATT_LVP` | 0x08 | |
| `I2C_CFG` | 0x09 | |
| `WDT_CNT` | 0x0A | |
| `WDT_KEY` | 0x0B | |
| `SYS_CMD` | 0x0C | Key 0xA in bits 7:4. |
| GPIO | 0x10 to 0x17 | |
| ADC | 0x20 to 0x2A | |
| PWM | 0x30 to 0x35 | |
| IRQ status | 0x40 to 0x42 | |
| IRQ masks | 0x43 to 0x45 | |
| `BTN_Status` | 0x48 | |
| NeoPixel | 0x50, and 0x60 to 0x9F | |
| RTC RAM | 0xA0 to 0xBF | |

IRQ mask setters take single items only. Use the `*All` variants for ALL/NONE.

## Official examples and libraries

- [StickS3 Arduino Program Compilation & Upload](https://docs.m5stack.com/en/arduino/m5sticks3/program)
- [Battery](https://docs.m5stack.com/en/arduino/m5sticks3/battery)
- [Button](https://docs.m5stack.com/en/arduino/m5sticks3/button)
- [Display](https://docs.m5stack.com/en/arduino/m5sticks3/display)
- [IMU](https://docs.m5stack.com/en/arduino/m5sticks3/imu)
- [IR NEC](https://docs.m5stack.com/en/arduino/m5sticks3/ir_nec)
- [Mic](https://docs.m5stack.com/en/arduino/m5sticks3/mic)
- [Speaker](https://docs.m5stack.com/en/arduino/m5sticks3/speaker)
- [Wakeup](https://docs.m5stack.com/en/arduino/m5sticks3/wakeup)
- [StickS3 Low-Power Configuration](https://docs.m5stack.com/en/arduino/m5sticks3/m5pm1)
- [M5PM1 Library](https://github.com/m5stack/M5PM1)
