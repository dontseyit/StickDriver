```text
▄▀▀▀▄ █▀█▀█  ▀█▀  ▄▀▀▀▄ █  ▄▀ █▀▀▀▄ █▀▀▀▄  ▀█▀  █   █ █▀▀▀▀ █▀▀▀▄
▀▄▄▄    █     █   █     █▄▀   █   █ █▄▄▄▀   █   █   █ █▄▄▄  █▄▄▄▀
▄   █   █     █   █   ▄ █ ▀▄  █   █ █ ▀▄    █   ▀▄ ▄▀ █     █ ▀▄
 ▀▀▀    ▀    ▀▀▀   ▀▀▀  ▀   ▀ ▀▀▀▀  ▀   ▀  ▀▀▀    ▀   ▀▀▀▀▀ ▀   ▀
```

StickDriver is a versatile firmware for [M5Stack StickS3](https://docs.m5stack.com/en/core/StickS3)

- It is a stable starting point to build your own application.
  - A firmware base and sandbox that facilitates easy development and stability.
  - Device hardware is already wired up and arbitrated behind the capability layer.
  - AGENTS.md and a packaged skill for application development.

- It's pocket instrument with a launcher, a web console, a system and diagnostics screen and of course evergrowing list of tools and games.


<!-- site:stick -->


## Flash it now

**[→ Flash StickDriver in your browser](https://dontseyit.github.io/stickdriver/#flash).** You need a USB-C cable and a StickS3. Connect, pick the port, and enjoy the multi-tool.

<!-- site:flasher -->

[Get started](docs/tutorials/first-steps.md) walks through the first flash, the buttons and a first reading. The [docs](docs/README.md) cover every app.

## Two branches, two purposes

**`main`** is the pocket instrument. It has the launcher, the web console, the system screen and the apps listed under [Status](#status). Flash it from your browser, no toolchain required.

With enough patience, there's more coming. See the [roadmap](docs/roadmap.md).

**[`sandbox`](https://github.com/dontseyit/stickdriver/tree/sandbox)** is the framework behind it, with nothing but the base apps. Start there if you'd rather build your own tools: `main` already has apps taking up flash memory.

Since everyone develops with agents nowadays, sandbox also carries an [`AGENTS.md`](AGENTS.md) and a packaged skill. A new session picks up the project's conventions from them. See [How to develop with an agent](docs/how-to/develop-with-an-agent.md).

## Build it yourself

```bash
git clone https://github.com/dontseyit/stickdriver
cd stickdriver
pio run -e sticks3            # build
pio run -e sticks3 -t upload  # flash
pio device monitor            # 115200, exception decoder on
pio test -e native            # the hardware-free maths, on your laptop
```

## Why it exists

I made this firmware to explore what the StickS3 can do, and to have a pocket device that does things as I carry it around, like a Sonic Screwdriver. That's where the name comes from.

I wasn't sure what to do with it, so I started with a clean architecture as the base. Whatever came next would then stay consistent and manageable. That means:

- Adding and removing a tool is easy.
- I don't have to think about hardware rules every time.
- A new agent session, or a new model, stays consistent.
- The code is easy to read, so I stay in the loop.
- Code quality and stability stay high.

In a nutshell: the capability layer holds the real, specific hardware constraints in one place, so app authors don't carry them. It abstracts the hardware and gives apps one standard interface.

Each app is developed in isolation from the others and uses the hardware safely and consistently. The tests are tied to actual measurements and to bugs I hit while using the stick in real life.

It worked well enough that I kept using it, and I wanted to make it **open source**. [Architecture](docs/explanation/architecture.md) has the details.

## Status

It ships these apps today:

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

I still run a larger private version on my own device, where I test and develop many other apps. A few of those aren't ready to be shared, and a couple have license concerns I haven't resolved. They're on the [roadmap](docs/roadmap.md) anyway.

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

**On WiFi specifically:** StickDriver doesn't join a network, because it was meant to work off the grid. It only has a web console through its own access point, for debugging and configuration. Joining a network is on the [roadmap](docs/roadmap.md).

## Writing an app

Each app is one directory in `src/apps/`, and adding it changes no other file.

If you're starting fresh, use the [`sandbox`](https://github.com/dontseyit/stickdriver/tree/sandbox) branch. [Write your first app](docs/tutorials/first-app.md) builds one step by step, and the [app reference](docs/reference/app.md) holds the rules.

## AI Disclaimer

I've been a software engineer for more than a decade, in life sciences. I don't have a hardware background, so the firmware was built with Claude Code.

## Contributing

There can be issues or inefficiencies, but I haven't made up my mind yet about accepting and handling pull requests. Don't hesitate to open an [issue](https://github.com/dontseyit/stickdriver/issues) to report a bug, start a discussion or request a feature. I can't promise a fast turnaround, but I read everything.

If you want to send code, see [CONTRIBUTING.md](CONTRIBUTING.md).

## License

Copyright (C) 2026 Seyit Zor. The code is GPL-3.0-or-later. See [LICENSE](LICENSE). Releases up to 0.2.0 stay under the MIT license.

As an additional permission under section 7 of the GPL, you may link the firmware with the precompiled libraries Espressif ships in ESP-IDF and arduino-esp32, and distribute the result without the source of those libraries.

The StickDriver name and the banner are not part of the license. Fork the firmware and build on it, name it your own.
