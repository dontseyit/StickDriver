# Roadmap

This page lists what the project plans to publish, in rough order. It gives no
dates.

## Apps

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
