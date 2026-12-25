# User guide

This guide covers the buttons, the screen and apps in the firmware release.

## Install

Open the [browser flasher](https://dontseyit.github.io/stickdriver/#flash) in
Chrome or Edge on a computer. Connect the stick over USB-C, press the install
button and select the stick's port.

The installer asks whether to erase the device. Erase it on the first install.
To keep your settings, calibration and notes on an update, leave the device
unerased.

To build from source, install
[PlatformIO](https://platformio.org/install/cli) and run:

```bash
git clone https://github.com/dontseyit/stickdriver
cd stickdriver
pio run -e sticks3 -t upload
```

An upload keeps your settings, calibration and notes. If the flasher or the
upload cannot find the device, see [Troubleshooting](#troubleshooting).

## Buttons

A is the wide button below the screen. B is the button on the right side.

| Press | What it does |
|---|---|
| A click | The app's main action. |
| A hold | The app's second action. It repeats while you hold. |
| B click | The next item, mode or page. |
| B hold | Back. It works in every app. |
| A and B together | The app's menu. In an app with no menu, it returns to the launcher. |

The footer of each screen names what A and B do there. The first page of HELP
shows this table on the device.

## Launcher

The launcher lists the apps. Press B to move the cursor and A to open an app.

GAMES and AUDIO are folders. Hold B inside one of their apps to return to the
folder, and hold B again to reach the launcher.

## Screen

The status bar shows the app's name, a short status tag and the battery level.

The panel dims after 30 seconds without a press and goes dark after two minutes.
Any press wakes it. A press that wakes a dark panel does nothing else, so
checking on a recording does not stop it.

The app keeps running while the panel is dark. Set the brightness and both
times on the SCREEN page of [SYSTEM](#system).

## Power

The power button belongs to the power chip, and the firmware leaves it as
M5Stack ships it. One click restarts the device. A double click switches it
off.

The firmware switches the device off when a chip reaches 90 °C. Let it cool,
then switch it on again.

## CONSOLE

CONSOLE starts the stick's own WiFi network and serves web pages to your phone.
The network exists only while CONSOLE is open.

1. Open CONSOLE. The screen shows a QR code, the network name `StickDriver` and
   a key.
2. Scan the code with your phone's camera. You can also join by hand with the
   name and the key.
3. Wait for the front page to open by itself. If it stays closed, open
   `http://192.168.4.1` in the browser.

The front page shows the device's readings and a button for each page. Today
the pages are the notes and a read-only list of the stored settings.

The network uses WPA2 with a key made once per device. Hold A to make a new
key. Every phone must then join again.

## GAMES

GAMES holds DIVERS, a formation shooter in the style of Galaxian (1979).

Tilt the stick to move. The gun fires on its own, one bullet at a time. Press A
to re-centre and hold A to pause. You have three lives.

## LEVEL

LEVEL has three screens, and B cycles them.

| Screen | What it measures |
|---|---|
| LEVEL | Tilt on two axes, total tilt, and slope in mm/m. |
| PROTRACTOR | The angle between two faces, with its complement, supplement and miter. |
| ROTATION | A turn measured by the gyroscope. It is signed and counts full turns. |

**Calibrate once.** Press A and B together and choose *Reversal zero*. Place the
stick on any flat surface and press A. Turn it 180° on the same spot and press A
again.

The level then reads to about 0.1°. *Flip axis calibration* in the same menu
takes six poses and also removes the sensor's bias and scale error.

Use each screen this way:

- **LEVEL:** press A to zero to the surface the stick rests on. Hold A to return
  to gravity. The reading shows two decimals only while `STABLE` is lit.
- **PROTRACTOR:** rest the stick on the first face and press A. Rotate it onto
  the second face and read the angle.
- **ROTATION:** hold still while it measures the gyroscope's zero. Press A to
  zero the reading, then turn. The `+/-` figure is the error bound.

The menu also holds these settings:

- **Hold** freezes the reading.
- **Tone** plays a pitch that rises as you near level.
- **Tone tracks** selects the tilt the tone follows.
- **Damping** selects how hard the reading is smoothed: Fast, Normal or Heavy.
- **Rotation axis** selects the axis ROTATION measures about.
- **Vial range** sets the full scale of the bubble.

Gravity cannot show a turn about the vertical. Use ROTATION for that turn.

## AUDIO

AUDIO holds ANALYSER, a sound analyser for the built-in microphone. B cycles
three views.

| View | What it shows |
|---|---|
| Spectrum | Level against frequency from 40 Hz to 8 kHz, on a logarithmic axis. |
| Waterfall | The spectrum over time. |
| Level | The sound level in dB, the raw sample peak and clipping. |

Press A to reset the peak holds. Hold A to switch between A and Z weighting.

The level is marked `approx` until you calibrate it:

1. Place the stick beside a sound level meter, on the same steady sound.
2. Press A and B together.
3. Press A to raise the number and B to lower it, until it matches the meter.
4. Press A and B together to apply.

The Level view shows raw sample counts. A quiet room and a dead microphone
therefore look different.

## NOTES

NOTES shows the notes the stick holds. You write them on your phone:

1. Open [CONSOLE](#console) and join its network.
2. Press the notes button on the front page.
3. Type the note and save it. The first line becomes its title on the device.

The stick holds up to 64 notes of 2048 bytes each. Reading them needs no
network.

In the list, B moves and A opens a note. In a note, B scrolls and A fills the
panel with the text. Hold A to return to the list.

The panel draws ASCII and the Turkish letters. Every other character becomes
`?`.

## SYSTEM

SYSTEM has four pages, and B cycles them.

| Page | What it holds |
|---|---|
| VITALS | Memory, battery, IMU rate, board name, firmware version and uptime. A plays a test beep. |
| THERMAL | The chip temperatures and the heat the board made itself. Hold A forgets the learned warm-up. |
| SCREEN | The brightness and the dim and sleep times. |
| SETTINGS | Library Mode. |

On SCREEN and SETTINGS, A moves the cursor and hold A changes the row.

THERMAL shows chip temperatures. The board has no sensor for the air, and a
chip always reads warmer than the room.

### SCREEN settings

| Row | Values | Default |
|---|---|---|
| brightness | 20 to 100 % in five steps | 40 % |
| dim after | 10, 30 or 60 s | 30 s |
| sleep after | 30 s, 1 min, 2 min, 15 min or never | 2 min |
| dim by | 10, 50 or 80 % of the brightness | 80 % |

A panel set to never sleep drains the battery faster. If *sleep after* is no
later than *dim after*, the panel goes dark without dimming first.

### Library Mode

Library Mode switches off every sound in every app. It stays on across a
restart. The status bar shows a `LIB` tag while it is on.

## HELP

HELP has a page for each app: what it is, how to use it and what to watch for.
B opens the next page and A the one before. The first page is the button table.

## Troubleshooting

**The flasher or the upload cannot find the device.** Put the stick in
download mode. M5Stack's
[upload guide](https://docs.m5stack.com/en/arduino/m5sticks3/program) says to
hold the side button for about two seconds, until the green LED blinks.

**The phone joins but no page opens.** Open `http://192.168.4.1` in the browser.
Keep CONSOLE open on the stick, because closing it stops the network.

**An app makes no sound.** Look for the `LIB` tag in the status bar. Switch
Library Mode off on the SETTINGS page of SYSTEM.

**The level reads off.** Run *Reversal zero* again from the LEVEL menu.

**The screen is dark.** Press A or B. The app is still running.

**The device switched itself off.** A chip reached 90 °C. Let the device cool,
then switch it on again.

**You want M5Stack's firmware back.** Flash it with
[M5Burner](https://docs.m5stack.com/en/uiflow/m5burner/intro), M5Stack's own
tool.

**Something else is wrong.** Open an
[issue](https://github.com/dontseyit/stickdriver/issues). Include the firmware
version from SYSTEM and the serial log from `pio device monitor`.
