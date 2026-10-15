# StickDriver

StickDriver is a versatile firmware base for the **M5Stack StickS3** that provides a framework with hardware services already wired up and arbitrated. It brings up the display, IMU, battery, audio, microphone, expansion port, WiFi and Bluetooth, so you can develop apps without wiring the hardware yourself and use the provided service interfaces. It comes with a ready-to-use web console over the stick's own WiFi AP.

The app registry allows further app development using the framework. Settings for each app are stored in NVS, and the base builds the HELP pages from what each app declares.

Apps are still being added; today it ships with the app launcher; the console, the system app, a digital level called LEVEL, a notepad called NOTES and a sound analyser called ANALYSER, as well as a game called DIVERS.

## Hardware

| | |
|---|---|
| SoC | ESP32-S3-PICO-1-N8R8, dual-core LX7 @ 240 MHz |
| Memory | 8 MB flash, 8 MB octal PSRAM |
| Display | 1.14" ST7789P3, 135x240 |
| IMU | BMI270 @ I2C 0x68 |
| Power | M5PM1 @ I2C 0x6e, 250 mAh cell |
| Audio | ES8311 codec, AW8737 amp, MEMS mic |
| Buttons | KEY1 G11, KEY2 G12 |
| Expansion | Hat2 bus, HY2.0-4P Port A |

The pin map, the board's quirks, battery and sleep are in
[docs/device.md](docs/device.md).

## Build

Install [PlatformIO](https://platformio.org/install/cli), then:

```bash
pio run -e sticks3            # build
pio run -e sticks3 -t upload  # flash
pio device monitor            # 115200, exception decoder on
pio test -e native            # the hardware-free maths, on your laptop
```

## CONSOLE

CONSOLE starts the stick's own WiFi access point and serves pages over it. The
network uses WPA2 with a key generated once per device. The screen shows the key
and a QR code that joins your phone to it.

The front page reports the battery, the die temperatures and free memory, and
links to the pages other apps register. Anyone who joins with the key can read
them. The network exists only while CONSOLE is open.

NOTES registers the `/notes` page. Type a note there on your phone, then open
NOTES on the stick to read it or show it full screen.

## GAMES

DIVERS is a formation shooter in the style of Galaxian (1979). Aliens sit in a
formation above you, and the ones that dive out of it can kill you. Tilt to move
and the gun fires on its own. `A` re-centres the tilt and holding `A` pauses.
You have one bullet at a time, so a miss costs you the shot until it clears.

DIVERS runs in portrait. Physics runs at 60 Hz and the screen redraws at 30 Hz.

GAMES is a folder that lists the games built into the firmware. Holding `B`
inside a game returns to this list. To add a game, write one app file that names
`games` as its parent.

## Adding an app

An app is one directory under `src/apps/`, and adding it changes no other file.
[docs/writing-apps.md](docs/writing-apps.md) covers the details. An app has this
shape:

```cpp
class MyApp : public sd::App { /* onStart, onEvent, onTick, onDraw */ };

const sd::AppInfo kInfo{ .id = "mine", .title = "MINE", .needs = sd::caps(sd::Cap::Imu) };
SD_REGISTER_APP(MyApp, kInfo)
```

Put the directory in `src/apps/` and build. The app appears in the launcher.

[docs/architecture.md](docs/architecture.md) describes how the framework fits
together.

## Licence

The code is MIT. See [LICENSE](LICENSE).

The StickDriver name and the banner are not part of that licence. Fork the
firmware and build on it, and give what you ship a name of your own.
