```text
▄▀▀▀▄ █▀█▀█  ▀█▀  ▄▀▀▀▄ █  ▄▀ █▀▀▀▄ █▀▀▀▄  ▀█▀  █   █ █▀▀▀▀ █▀▀▀▄
▀▄▄▄    █     █   █     █▄▀   █   █ █▄▄▄▀   █   █   █ █▄▄▄  █▄▄▄▀
▄   █   █     █   █   ▄ █ ▀▄  █   █ █ ▀▄    █   ▀▄ ▄▀ █     █ ▀▄
 ▀▀▀    ▀    ▀▀▀   ▀▀▀  ▀   ▀ ▀▀▀▀  ▀   ▀  ▀▀▀    ▀   ▀▀▀▀▀ ▀   ▀
```

This is the `sandbox` branch: the StickDriver framework for the
[M5Stack StickS3](https://docs.m5stack.com/en/core/StickS3), with only its base
apps. Start here to build your own tools.

The [`main`](https://github.com/dontseyit/stickdriver) branch adds the published
apps. It is also the firmware that the browser flasher installs.

## What is here

- The framework: the app registry, the capability layer, the services, the UI
  and the web console.
- Four base apps: the launcher, CONSOLE, SYSTEM and HELP.
- The host tests for the hardware-free code.

## Build

Install [PlatformIO](https://platformio.org/install/cli), then run:

```bash
git clone -b sandbox https://github.com/dontseyit/stickdriver
cd stickdriver
pio run -e sticks3            # build
pio run -e sticks3 -t upload  # flash
pio device monitor            # the serial log, 115200 baud
pio test -e native            # the hardware-free maths, on your computer
```

## Write an app

An app is one directory under `src/apps/`. Adding it changes no other file.

```cpp
class MyApp : public sd::App { /* onStart, onEvent, onTick, onDraw */ };

const sd::AppInfo kInfo{ .id = "mine", .title = "MINE", .needs = sd::caps(sd::Cap::Imu) };
SD_REGISTER_APP(MyApp, kInfo)
```

Build, and MINE appears in the launcher.

| Doc | What it covers |
|---|---|
| [Write your first app](docs/tutorials/first-app.md) | A small app, built step by step. |
| [App reference](docs/reference/app.md) | The app contract and the rules. |
| [Capabilities](docs/reference/capabilities.md) | The hardware an app can ask for. |
| [Architecture](docs/explanation/architecture.md) | The layers and how they fit together. |
| [Theme](docs/reference/theme.md) | Colours and fonts. |
| [Device](docs/reference/device.md) | Pins, power, battery and the board's quirks. |

To go further, add [a sensor](docs/how-to/add-a-sensor.md),
[a console page](docs/how-to/add-a-console-page.md) or
[a peripheral](docs/how-to/add-a-peripheral.md).

The [docs](https://github.com/dontseyit/stickdriver/blob/main/docs/README.md) on
`main` cover the buttons and every published app.

## Work with an agent

The branch carries an [AGENTS.md](AGENTS.md) and a `new-app` skill for Claude
Code. A new session reads them and follows the project's conventions.
[How to develop with an agent](docs/how-to/develop-with-an-agent.md) describes
the setup.

## License

Copyright (C) 2026 Seyit Zor. The code is GPL-3.0-or-later. See
[LICENSE](LICENSE).

As an additional permission under section 7 of the GPL, you may link the
firmware with the precompiled libraries Espressif ships in ESP-IDF and
arduino-esp32, and distribute the result without the source of those libraries.

The StickDriver name and the banner are not part of the license. Fork the
firmware and build on it, name it your own.
