# Roadmap

This page lists what the project plans to publish, in rough order. It gives no
dates.

## Next apps

These apps already run on the author's device and are being prepared for
release. BUS and SENSORS come first, because PORT.A has no published app yet.

| App | Listed in | What it does |
|---|---|---|
| BUS | PORT | Scans the expansion port and names the I2C parts that answer. |
| SENSORS | PORT | Reads the parts plugged into PORT.A, one page per part. |
| MINES | GAMES | Minesweeper, aimed by turning the wrist. |
| PIX | GAMES | Fill-a-Pix puzzles that never need a guess. |
| VIBRATION | SHAKE | Shows a 0 to 200 Hz spectrum from the accelerometer. It also works as a contact tachometer. |
| THROW | launcher | Measures how high you threw the stick, from its time in free fall. |
| SHOCK LOG | SHAKE | Logs peak g with timestamps, or sounds an alarm when the stick moves. |
| CALIBRATION | SYSTEM | Lists every constant the device was told, starting with the microphone offset. |

## Later apps

These apps need more work before release, and some wait on a licence question.

| App | What it does |
|---|---|
| TIMER | A countdown with an alarm, and a stopwatch. |
| SYNTH | A generative instrument that you shape by tilting the stick. |
| VOICE | Records a few seconds and plays them back through an effect. |
| RIDE | Measures road roughness and ride comfort from a pocket. |
| ROOMS | Recognises a room and logs its noise through a night. |
| ROBOT JIG | Measures the repeatability and backlash of a robot joint. |
| MOTION | Detects movement from WiFi channel state information. |
| IR CLONE | Copies a button from an infrared remote and sends it back. |
| GPS | Shows position, satellites and time from the M5Stack GPS unit on PORT.A. |
| RF GEN | A sub-GHz signal source for a CC1101 board on the Hat2 pins. |

The base already holds the capability rules for infrared, GPS and the RF board:
`Cap::Ir`, `Cap::Gps` and `Cap::RfPack`. Their drivers ship with these apps.

## Framework

- **Join a WiFi network.** Today the stick only starts its own access point for
  CONSOLE.

## Project

- **App pages.** The site gets a page for each app.
