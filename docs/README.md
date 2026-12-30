# StickDriver documentation

The pages are sorted by what you need.

| You want to | Read |
|---|---|
| Learn by doing | [Tutorials](#tutorials) |
| Get a task done | [How-to guides](#how-to-guides) |
| Look something up | [Reference](#reference) |
| Understand why | [Explanation](#explanation) |

## Tutorials

- [Get started with StickDriver](tutorials/first-steps.md): flash the stick, learn the two buttons and take a first reading.
- [Write your first app](tutorials/first-app.md): build a working app in one file and watch it appear in the launcher.

## How-to guides

Use the stick:

- [Install or update the firmware](how-to/install.md): from the browser or from source.
- [Connect a phone](how-to/connect-a-phone.md): join the stick's own network.
- [Write a note](how-to/write-a-note.md): type on a phone, read it on the stick.
- [Calibrate the level](how-to/calibrate-the-level.md): zero it to about 0.1°.
- [Calibrate the microphone](how-to/calibrate-the-microphone.md): match it to a sound level meter.

Build on the framework:

- [Add a sensor](how-to/add-a-sensor.md): one driver file for a part on PORT.A.
- [Add a page to the console](how-to/add-a-console-page.md): a web page beside the feature's code.
- [Add a peripheral](how-to/add-a-peripheral.md): a new capability bit and its rules.
- [Develop with an agent](how-to/develop-with-an-agent.md): what the repository gives a coding agent, and how to run a session.

## Reference

The stick:

- [Controls](reference/controls.md): buttons, launcher, screen and power.
- [Troubleshooting](reference/troubleshooting.md): symptoms and fixes.

The apps, in launcher order:

- [CONSOLE](reference/apps/console.md): the stick's own network and web pages.
- [DIVERS](reference/apps/divers.md): a formation shooter, steered by tilt.
- [MINES](reference/apps/mines.md): Minesweeper, aimed by the wrist.
- [PIX](reference/apps/pix.md): Fill-a-Pix puzzles that need no guess.
- [LEVEL](reference/apps/level.md): a level, a protractor and a rotation gauge.
- [ANALYSER](reference/apps/analyser.md): sound spectrum, waterfall and level.
- [SHOCK LOG](reference/apps/shock-log.md): a peak-g logger and a tilt alarm.
- [VIBRATION](reference/apps/vibration.md): what a machine shakes at.
- [THROW](reference/apps/throw.md): how high the stick was thrown.
- [NOTES](reference/apps/notes.md): notes written from a phone.
- [BUS](reference/apps/bus.md): an I2C scanner for the expansion port.
- [SENSORS](reference/apps/sensors.md): readings from units on the port.
- [SYSTEM](reference/apps/system.md): board vitals and device settings.
- [CALIBRATION](reference/apps/calibration.md): the microphone offset and a speaker test.

The framework:

- [App reference](reference/app.md): the app contract and the rules.
- [Capabilities](reference/capabilities.md): the hardware an app can ask for.
- [Theme](reference/theme.md): colours, type and layout.
- [Device](reference/device.md): the board, its pins and its power chip.

## Explanation

- [Architecture](explanation/architecture.md): the layers, and why adding a tool changes no other file.

## Project

- [Roadmap](roadmap.md): what is planned.
