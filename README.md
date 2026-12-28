```text
▄▀▀▀▄ █▀█▀█  ▀█▀  ▄▀▀▀▄ █  ▄▀ █▀▀▀▄ █▀▀▀▄  ▀█▀  █   █ █▀▀▀▀ █▀▀▀▄
▀▄▄▄    █     █   █     █▄▀   █   █ █▄▄▄▀   █   █   █ █▄▄▄  █▄▄▄▀
▄   █   █     █   █   ▄ █ ▀▄  █   █ █ ▀▄    █   ▀▄ ▄▀ █     █ ▀▄
 ▀▀▀    ▀    ▀▀▀   ▀▀▀  ▀   ▀ ▀▀▀▀  ▀   ▀  ▀▀▀    ▀   ▀▀▀▀▀ ▀   ▀
```

A pocket firmware turns [M5Stack StickS3](https://docs.m5stack.com/en/core/StickS3) into an instrument.

- It ships ready to go, with the launcher, web console, a system/diagnostics screen, and games.
- It is a starting point if you'd rather build your own tools and develop further applications. 

StickDriver implements a good firmware architecture for consistent and easy development of StickS3. Then it implements further apps as a multi-tool instrument. The hardware is already wired up and the implemented capabilities and service layer streamlines the development. So a new app can reach for a capability that's already arbitrated correctly. 

## Flash it now

**[→ Flash StickDriver in your browser](https://dontseyit.github.io/stickdriver/#flash).** Just a USB-C cable and a StickS3. Connect, pick the port, and enjoy the multi-tool.

The [user guide](docs/user-guide.md) covers the buttons and each app.

## Two branches, two purposes

**`main`** is the pocket instrument. It ships ready to go, with the launcher, the web console, a system/diagnostics screen, and the apps listed under [Status](#status). Flash it from your browser and it's ready, no toolchain required.

With enough patience, there's more coming. See the [roadmap](docs/roadmap.md).

**[`sandbox`](https://github.com/dontseyit/stickdriver/tree/sandbox)** is the framework behind it, with nothing but the foundational apps. It's the starting point if you'd rather build your own tools and develop further applications. Since everyone develops with agents nowadays, sandbox also carries an [`AGENTS.md`](AGENTS.md) and a packaged skill, so a new session picks up the same conventions as the rest of the project instead of relearning them from scratch. See [`development.md`](docs/development.md) for how that's set up.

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

This firmware was primarily created to explore the device’s capabilities while having a pocket device that do things as I carry it around; like a Sonic Screwdriver, that's where the name comes from. 

I wasn't sure what to do with it so I started with clean architecture as the base, so whatever comes next stays consistent and manageable. That means:
- Adding and removing a tool is easy.
- I don't have to think about hardware rules every time.
- A new agent session, or a model stays consistent.
- It's easy to read code and staying in the loop.
- Maintaining high code quality and stability.

In a nutshell:

Stickdriver capability layer holds real, specific hardware constraints in one place instead of leaving them to app authors. The layer abstracts hardware capabilities and provides a standard interface to use. Each app is then developed in isolation from the others, using device capabilities safely and consistently. Further apps can be developed without thinking about the hardware wiring. Tests are tied to actual measurements and real historical bugs I've hit testing and using the device in real life.

It worked well enough that I kept using it, and I wanted to make it **open-source**. 

## Status

It ships the below apps today:

- CONSOLE: Web interface served through device AP. Holds system information, logs, and configuration.
- DIVERS: A formation shooter game inspired by Galaxian (1979).
- MINES: A mine-clearing puzzle inspired by Minesweeper, aimed by turning the wrist.
- PIX: Logic puzzles inspired by Fill-a-Pix that never need a guess.
- ANALYSER: Live audio spectrum, waterfall and A-weighted level from the built-in microphone.
- CALIBRATION: The microphone offset, set against a reference meter, and a speaker test. Listed in SYSTEM.
- LEVEL: A classic level app. Two-axis tilt to about 0.1°, a protractor, and a gyro gauge.
- VIBRATION: A 0 to 200 Hz spectrum from the accelerometer, with the peak in milli-g and rpm.
- SHOCK LOG: Logs peak g with timestamps, or sounds an alarm when the stick is moved.
- THROW: Measures how high you threw the stick, from its time in free fall.
- NOTES: Notes on the stick screen.
- BUS: An I2C scanner for the expansion port, with a register dump and a wiring check.
- SENSORS: Reads the ENV III and Ultrasonic I2C units on the expansion port.

<p>
  <img src="site/screens/level.svg" width="240" alt="The LEVEL screen">
  <img src="site/screens/analyser.svg" width="240" alt="The ANALYSER screen">
  <img src="site/screens/notes.svg" width="240" alt="The NOTES screen">
</p>

I still run a larger private version on my own device, testing and developing many other applications. A few of those aren't ready enough to be shared, and a couple have license concerns I haven't resolved. They're on the [roadmap](docs/roadmap.md) anyway.

| Capability | Framework | In use today |
|---|---|---|
| Display | ready | every app |
| IMU (accel + gyro) | ready | LEVEL, DIVERS, MINES, PIX, VIBRATION, SHOCK LOG, THROW, SYSTEM |
| Buttons (click / hold / chord) | ready | every app |
| Battery & power | ready | status bar |
| WiFi — device's own access point | ready | CONSOLE |
| WiFi — joining your network | **not yet** | see below |
| Bluetooth scanning | ready (service) | no shipped app yet |
| Speaker | ready (service) | LEVEL, SHOCK LOG, SYSTEM, CALIBRATION |
| Microphone | ready (service) | ANALYSER, CALIBRATION |
| PORT.A / EXT_5V (Grove, Hat) | ready (service) | BUS, SENSORS |
| Infrared LED + receiver | capability rules only | driver on the [roadmap](docs/roadmap.md) |

**On WiFi specifically:** StickDriver doesn't join a network, because it was meant to work off the grid, it only has a web console through its AP for debugging and configuration. Adding the ability to join a network is on the [roadmap](docs/roadmap.md).

## Writing an app

Each app is a directory in `src/apps/`.

If you're starting fresh, use the [`sandbox`](https://github.com/dontseyit/stickdriver/tree/sandbox) branch; `main` already has apps taking up flash memory. See [docs/writing-apps.md](docs/writing-apps.md).

## AI Disclaimer

I've been a software engineer for more than a decade, in life sciences. I don't have a hardware background, so the firmware was built with Claude Code.

## Contributing

There can be issues or inefficiencies, but I haven't made my mind yet about accepting and handling pull requests. Don't hesitate to open an [issue](https://github.com/dontseyit/stickdriver/issues) to report a bug or start a discussion, request features. I can't promise a fast turnaround, but I read everything.

If you want to send code, see [CONTRIBUTING.md](CONTRIBUTING.md).

## License

The code is MIT. See [LICENSE](LICENSE).

The StickDriver name and the banner are not part of the license. Fork the firmware and build on it, name it your own.

