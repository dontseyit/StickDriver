```text
▄▀▀▀▄ █▀█▀█  ▀█▀  ▄▀▀▀▄ █  ▄▀ █▀▀▀▄ █▀▀▀▄  ▀█▀  █   █ █▀▀▀▀ █▀▀▀▄
▀▄▄▄    █     █   █     █▄▀   █   █ █▄▄▄▀   █   █   █ █▄▄▄  █▄▄▄▀
▄   █   █     █   █   ▄ █ ▀▄  █   █ █ ▀▄    █   ▀▄ ▄▀ █     █ ▀▄
 ▀▀▀    ▀    ▀▀▀   ▀▀▀  ▀   ▀ ▀▀▀▀  ▀   ▀  ▀▀▀    ▀   ▀▀▀▀▀ ▀   ▀
```

StickDriver is firmware for the **M5Stack StickS3**. It turns the stick into a
set of small tools: a spirit level, a sound analyser, a notepad you fill from
your phone, and a game. The base starts the hardware and shares it between
apps, so a new tool only draws its screen and answers two buttons.

<p>
  <img src="site/screens/level.svg" width="240" alt="The LEVEL screen">
  <img src="site/screens/analyser.svg" width="240" alt="The ANALYSER screen">
  <img src="site/screens/notes.svg" width="240" alt="The NOTES screen">
</p>

## What it does today

| App | What it does |
|---|---|
| LEVEL | Two-axis tilt to about 0.1° after a one-time calibration, a protractor, and a gyro gauge. |
| ANALYSER | Live spectrum, waterfall and A-weighted level from the built-in microphone. |
| NOTES | Notes you type on your phone, to read on the stick or show full screen. |
| CONSOLE | Web pages the stick serves to your phone: battery, temperatures, and a page per app. |
| DIVERS | A formation shooter in the style of Galaxian (1979). Tilt to move, and the gun fires on its own. |

CONSOLE starts the stick's own WiFi network, protected by WPA2 with a key made
once per device. The screen shows the key and a QR code that joins your phone.
The network exists only while CONSOLE is open.

More apps are in progress.

## Try it

Install [PlatformIO](https://platformio.org/install/cli), connect the stick over
USB-C, then run:

```bash
pio run -e sticks3 -t upload  # build and flash
pio device monitor            # the serial log, 115200 baud
pio test -e native            # the hardware-free maths, on your laptop
```

Press B to move through the launcher and A to open an app. Hold B in any app to
come back.

## Write an app

An app is one directory under `src/apps/`. Adding it changes no other file.

```cpp
class MyApp : public sd::App { /* onStart, onEvent, onTick, onDraw */ };

const sd::AppInfo kInfo{ .id = "mine", .title = "MINE", .needs = sd::caps(sd::Cap::Imu) };
SD_REGISTER_APP(MyApp, kInfo)
```

Build, and MINE appears in the launcher.
[docs/writing-apps.md](docs/writing-apps.md) covers the rest, and
[docs/architecture.md](docs/architecture.md) describes how the framework fits
together. The pins, power, battery and sleep are in
[docs/device.md](docs/device.md).

## Licence

The code is MIT. See [LICENSE](LICENSE).

The StickDriver name and marks are not part of that licence. Fork the firmware,
build on it, and give what you ship a name of your own.
