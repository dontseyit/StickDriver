# Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| The flasher or the upload cannot find the stick. | The stick is not in download mode. | Hold the side button for about two seconds, until the green LED blinks. M5Stack's [upload guide](https://docs.m5stack.com/en/arduino/m5sticks3/program) describes it. |
| The stick stays dark after flashing. | It has not restarted. | Click the side button once. |
| The phone joins CONSOLE but no page opens. | The page did not open by itself. | Open `http://192.168.4.1` in the browser. Keep CONSOLE open on the stick, because closing it stops the network. |
| An app makes no sound. | Library Mode is on. The status bar shows `LIB`. | Switch Library Mode off on the SETTINGS page of [SYSTEM](apps/system.md#library-mode). |
| The level reads off. | The calibration is missing or old. | Run *Reversal zero* again. See [How to calibrate the level](../how-to/calibrate-the-level.md). |
| The screen is dark. | The panel sleeps. The app is still running. | Press A or B. |
| The stick switched itself off. | A chip reached 90 °C. | Let the stick cool, then switch it on again. |
| A unit on PORT.A does not answer. | The plug, the clock speed or a stuck bus. | Read the top line of [BUS](apps/bus.md#when-nothing-answers). |

To get M5Stack's firmware back, see
[How to install or update the firmware](../how-to/install.md#go-back-to-m5stacks-firmware).

For anything else, open an
[issue](https://github.com/dontseyit/stickdriver/issues). Include the firmware
version from SYSTEM and the serial log from `pio device monitor`.
