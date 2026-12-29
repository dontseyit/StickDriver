# Capabilities

An app names the hardware it needs in `AppInfo::needs`:

```cpp
.needs = Cap::Display | Cap::Imu,
```

The shell acquires that set before `onStart()` and releases it after
`onStop()`. [`src/core/Caps.h`](../../src/core/Caps.h) declares the bits.

## Bits

| Bit | Hardware |
|---|---|
| `Cap::Display` | The panel. |
| `Cap::Imu` | The BMI270 accelerometer and gyroscope. |
| `Cap::Speaker` | The speaker and its amplifier. |
| `Cap::Mic` | The microphone. |
| `Cap::Ext5V` | The 5 V rail of the Grove and Hat connectors. |
| `Cap::PortA` | External I2C on G9 and G10. |
| `Cap::WiFi` | The WiFi radio. |
| `Cap::Ble` | The Bluetooth radio. |
| `Cap::Ir` | The infrared LED on G46 and the receiver on G42. |
| `Cap::Gps` | A GPS unit on PORT.A, as a UART. |
| `Cap::RfPack` | A CC1101 and nRF24 board on the Hat2 SPI pins, G1 to G8. |

The base declares `Cap::Ir`, `Cap::Gps` and `Cap::RfPack`. Their drivers ship
with the apps that use them.

## Rules

`expandImplied()` in `src/core/Caps.cpp` applies these rules to every request.

| Request | Effect |
|---|---|
| `PortA` | Adds `Ext5V`. |
| `Gps` | Adds `Ext5V`, removes `PortA`. |
| `Ir` | Adds `Ext5V`, removes `Speaker`. |
| `Mic` | Removes `Speaker`. |
| Library Mode on | Removes `Speaker`. |
| `WiFi` | Removes `Ble`. |

A removed bit is not acquired.
[Architecture](../explanation/architecture.md#capabilities-arbitrate-the-hardware)
gives the reason for each rule.

## A capability for part of the time

Call `apps().requestCaps(extra)` for a peripheral the app needs only some of
the time. LEVEL drops the speaker this way when its tone is off.

[How to add a peripheral](../how-to/add-a-peripheral.md) covers a new bit.
