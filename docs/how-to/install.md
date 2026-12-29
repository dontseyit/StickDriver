# How to install or update the firmware

Install StickDriver from the browser, or build it from source.

## Install from the browser

The flasher needs Chrome or Edge on a computer and a USB-C cable.

1. Open the [browser flasher](https://dontseyit.github.io/stickdriver/#flash).
2. Connect the stick over USB-C.
3. Press the install button and select the stick's port.
4. Answer the installer's question about erasing the device. Erase it on the
   first install. Leave it unerased on an update, to keep your settings,
   calibration and notes.

## Build from source

Install [PlatformIO](https://platformio.org/install/cli), then run:

```bash
git clone https://github.com/dontseyit/stickdriver
cd stickdriver
pio run -e sticks3 -t upload
```

An upload keeps your settings, calibration and notes.

If the port does not appear or the stick stays dark, see
[Troubleshooting](../reference/troubleshooting.md).

## Go back to M5Stack's firmware

Flash it with [M5Burner](https://docs.m5stack.com/en/uiflow/m5burner/intro),
M5Stack's own tool.
