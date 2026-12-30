```text
▄▀▀▀▄ █▀█▀█  ▀█▀  ▄▀▀▀▄ █  ▄▀ █▀▀▀▄ █▀▀▀▄  ▀█▀  █   █ █▀▀▀▀ █▀▀▀▄
▀▄▄▄    █     █   █     █▄▀   █   █ █▄▄▄▀   █   █   █ █▄▄▄  █▄▄▄▀
▄   █   █     █   █   ▄ █ ▀▄  █   █ █ ▀▄    █   ▀▄ ▄▀ █     █ ▀▄
 ▀▀▀    ▀    ▀▀▀   ▀▀▀  ▀   ▀ ▀▀▀▀  ▀   ▀  ▀▀▀    ▀   ▀▀▀▀▀ ▀   ▀
```

StickDriver is firmware for the [M5Stack StickS3](https://docs.m5stack.com/en/core/StickS3),
built as a sandbox for pocket instruments.

The hardware is already wired up and arbitrated behind a capability layer, so a
new tool is one directory that changes nothing else. Flash the ready-made apps
from your browser and carry a multi-tool in your pocket, or start from the
sandbox and build your own.

**TL;DR:** **[Flash StickDriver](https://dontseyit.github.io/StickDriver/#flash).**

## The sandbox

StickDriver is built with one rule holds it together **"Adding a tool must not require 
touching a tool that already works."** 

An app is one directory under `src/apps/`. It registers itself and declares the
hardware it needs, and the framework cover the rest. There is no shared enum,
switch statement or launcher list to edit, so adding or removing an app does not
change any other file.

The hardware rules are implemented with a capability layer. Addressing the real conflicts 
such as the microphone not working while the speaker amplifier is on or
PORT.A needs a power rail that M5Unified switches off at boot, WiFi and BLE
share one radio etc. The capability layer holds these rules and arbitrates them, so
an app asks for what it needs and don't carry the constraints itself.

This is what keeps development consistent and efficient, whether you write the
code or an agent does. The hardware behaves the same way under every app, a new
agent session or model picks up the same conventions, and the hardware-free
maths runs as host tests on your laptop, tied to real measurements and real bugs
from real world testing.

The repository carries an [`AGENTS.md`](AGENTS.md) and a packaged skill for
adding an app, so a coding agent starts from the project's conventions on its
first message. [How to develop with an agent](docs/how-to/develop-with-an-agent.md)
walks through a session.

Start from the [`sandbox`](https://github.com/dontseyit/stickdriver/tree/sandbox)
branch: the framework and the base apps, with flash memory left for your own
tools. [Write your first app](docs/tutorials/first-app.md) builds one step by
step. [Architecture](docs/explanation/architecture.md) explains the layers and
the reasons behind them.

## Why it exists

I made this firmware to explore what the StickS3 can do, and to have a pocket
device that does things as I carry it around, like a Sonic Screwdriver. That is
where the name comes from.

I wasn't sure what to build first, so I started with a clean architecture as the
base. Whatever came next would then stay consistent and manageable. Adding and
removing a tool is easy. I don't have to think about hardware rules every time.
A new agent session, or a new model, stays consistent. The code is easy to read,
so I stay in the loop.

The capability layer holds the real, specific hardware constraints in one place,
so app authors don't carry them. Each app is developed in isolation and uses the
hardware safely and consistently. The tests are tied to actual measurements and
to bugs I hit while using the stick in real life.

It worked well enough that I kept using it, and I wanted to make it open source.
[Architecture](docs/explanation/architecture.md) has the details.

## Flash it from your browser

If you would rather use the stick than build for it, flash the ready-made
firmware. You need a USB-C cable and a StickS3. Open the page in Chrome or Edge
on a computer, connect, pick the port, and the multi-tool is on the stick.

**[Flash StickDriver in your browser](https://dontseyit.github.io/StickDriver/#flash).** 
No toolchain required.

This is the `main` branch and latest release. See [What ships today](#what-ships-today). 
[Get started](docs/tutorials/first-steps.md) walks through the first flash, the two buttons and a first reading. The [docs](docs/README.md) cover every app.


## What ships today

These apps ship on `main`:

- [CONSOLE](docs/reference/apps/console.md): a web interface served from the stick's own access point. It holds system information, logs and configuration.
- [DIVERS](docs/reference/apps/divers.md): a formation shooter inspired by Galaxian (1979).
- [MINES](docs/reference/apps/mines.md): a mine-clearing puzzle inspired by Minesweeper, aimed by turning the wrist.
- [PIX](docs/reference/apps/pix.md): logic puzzles inspired by Fill-a-Pix that never need a guess.
- [ANALYSER](docs/reference/apps/analyser.md): live audio spectrum, waterfall and A-weighted level from the built-in microphone.
- [CALIBRATION](docs/reference/apps/calibration.md): the microphone offset, set against a reference meter, and a speaker test. Listed in SYSTEM.
- [LEVEL](docs/reference/apps/level.md): a classic level app. Two-axis tilt to about 0.1°, a protractor and a gyro gauge.
- [VIBRATION](docs/reference/apps/vibration.md): a 0 to 200 Hz spectrum from the accelerometer, with the peak in milli-g and rpm.
- [SHOCK LOG](docs/reference/apps/shock-log.md): logs peak g with timestamps, or sounds an alarm when the stick is moved.
- [THROW](docs/reference/apps/throw.md): measures how high you threw the stick, from its time in free fall.
- [NOTES](docs/reference/apps/notes.md): notes on the stick's screen.
- [BUS](docs/reference/apps/bus.md): an I2C scanner for the expansion port, with a register dump and a wiring check.
- [SENSORS](docs/reference/apps/sensors.md): reads the ENV III and Ultrasonic I2C units on the expansion port.

<p>
  <img src="site/screens/level.svg" width="240" alt="The LEVEL screen">
  <img src="site/screens/analyser.svg" width="240" alt="The ANALYSER screen">
  <img src="site/screens/notes.svg" width="240" alt="The NOTES screen">
</p>

I still run a larger private version on my own device, where I test and develop
many other apps. A few of those aren't ready to be shared, and a couple have
license concerns I haven't resolved. They're on the [roadmap](docs/roadmap.md)
anyway.

| Capability | Framework | In use today |
|---|---|---|
| Display | ready | every app |
| IMU (accel + gyro) | ready | LEVEL, DIVERS, MINES, PIX, VIBRATION, SHOCK LOG, THROW, SYSTEM |
| Buttons (click / hold / chord) | ready | every app |
| Battery & power | ready | status bar |
| WiFi, the device's own access point | ready | CONSOLE |
| WiFi, joining your network | **not yet** | see below |
| Bluetooth scanning | ready (service) | no shipped app yet |
| Speaker | ready (service) | LEVEL, SHOCK LOG, SYSTEM, CALIBRATION |
| Microphone | ready (service) | ANALYSER, CALIBRATION |
| PORT.A / EXT_5V (Grove, Hat) | ready (service) | BUS, SENSORS |
| Infrared LED + receiver | capability rules only | driver on the [roadmap](docs/roadmap.md) |

**On WiFi specifically:** StickDriver doesn't join a network, because it was
meant to work off the grid. It only has a web console through its own access
point, for debugging and configuration. Joining a network is on the
[roadmap](docs/roadmap.md).

## Build it yourself

```bash
git clone https://github.com/dontseyit/stickdriver
cd stickdriver
pio run -e sticks3            # build
pio run -e sticks3 -t upload  # flash
pio device monitor            # 115200, exception decoder on
pio test -e native            # the hardware-free maths, on your laptop
```

## AI Disclaimer

I've been a software engineer for more than a decade, in life sciences. I don't
have a hardware background, so the firmware was built with Claude Code.

## Contributing

There can be issues or inefficiencies, but I haven't made up my mind yet about
accepting and handling pull requests. Don't hesitate to open an
[issue](https://github.com/dontseyit/stickdriver/issues) to report a bug, start a
discussion or request a feature. I can't promise a fast turnaround, but I read
everything.

If you want to send code, see [CONTRIBUTING.md](CONTRIBUTING.md).

## License

Copyright (C) 2026 Seyit Zor. The code is GPL-3.0-or-later. See [LICENSE](LICENSE). Releases up to 0.2.0 stay under the MIT license.

As an additional permission under section 7 of the GPL, you may link the firmware with the precompiled libraries Espressif ships in ESP-IDF and arduino-esp32, and distribute the result without the source of those libraries.

The StickDriver name and the banner are not part of the license. Fork the firmware and build on it, name it your own.
