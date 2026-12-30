# Architecture

StickDriver runs unrelated tools inside one shared shell. A level, a spectrum
analyser and a game share the same screen, the same two buttons and the same
battery, yet none of them knows about the others.

The whole design follows one rule:

> **Adding a tool must not require touching a tool that already works.**

Apps register themselves, so the launcher needs no edit. A capability layer owns
the hardware and its conflicts, so an app asks for what it needs instead of
driving pins. The maths a screen cannot prove lives in a hardware-free layer
with host tests.

## Layers

```
                  ┌───────────────────────────────────────────┐
   apps/          │ LEVEL   NOTES   SYSTEM   (…)              │  one directory each
                  ├───────────────────────────────────────────┤
   core/          │ AppManager   AppRegistry   App   Events   │  lifecycle
                  ├───────────────────────────────────────────┤
   ui/            │ Canvas   Widgets   Theme                  │  one look
                  ├───────────────────────────────────────────┤
   sensors/       │ SensorRegistry   SHT3x   QMP6988   (…)    │  PORT.A drivers
                  ├───────────────────────────────────────────┤
   services/      │ ServiceHub  Imu  Input  Power  Settings   │  owns hardware
                  ├───────────────────────────────────────────┤
   mathx/         │ Vec3  Thermal  ButtonGrammar  WifiQr      │  no hardware
                  ├───────────────────────────────────────────┤
                  │ M5Unified / M5GFX / Arduino-ESP32         │
                  └───────────────────────────────────────────┘
```

Each layer depends only on the layers below it. `mathx/` includes no Arduino
header, so its tests run on the host (see [Testing](#testing)).

## Apps register themselves

An app ends its `.cpp` with `SD_REGISTER_APP(MyApp, kInfo)`. The macro
constructs an `sd::AppRegistrar` at static-init time, and the registrar adds
the app's `AppInfo` and a factory to `AppRegistry`.

The registry keeps its storage in a function-local static. The storage
therefore exists on first use, whatever the static-initialisation order.

Adding an app changes no existing file. There is no shared enum, switch
statement or launcher list to edit. The launcher lists whatever the registry
holds, and an app that names a `parent` appears in that parent's list, as the
games do in GAMES and CALIBRATION does in SYSTEM.

The factory builds an app on launch, and `AppManager` destroys it on exit. An
app that is not running uses only the memory of its `AppInfo`. Anything that
must survive exit goes in `Settings`.

## Capabilities arbitrate the hardware

Several StickS3 peripherals conflict with one another:

- the microphone records nothing while the speaker amplifier is powered;
- PORT.A needs the `EXT_5V` rail, and M5Unified switches that rail off at boot;
- the infrared receiver reads nothing while the speaker amplifier is powered,
  and the infrared LED and receiver sit on `EXT_5V` too;
- the GPS unit uses PORT.A's two wires as a UART, so it and the I2C bus cannot
  be open together;
- WiFi and BLE share one 2.4 GHz front end, so running both halves each one's
  rate.

Each app declares the peripherals it needs, and the framework acquires them.
`AppManager` passes the mask to `ServiceHub::applyCaps()` before `onStart()`
and clears it after `onStop()`.

One function, `expandImplied()`, holds every conflict rule.
[Capabilities](../reference/capabilities.md) lists the rules.

The same function enforces Library Mode, the device-wide silence switch on
SYSTEM.

### A conflict removes a bit

A conflict removes the losing bit from the mask, so `_active` lists only
peripherals that started. When the user turns Library Mode off, the mask
changes and the next request starts the speaker.

### Release comes before acquire

`applyCaps()` releases before it acquires, so a conflicting peripheral is freed
before its replacement starts. `PowerService` refcounts `EXT_5V`, so one
consumer cannot switch the rail off while another still uses it.

`applyCaps()` sequences `EXT_5V` explicitly, and other capabilities follow bit
position. A rail comes up before anything on it and goes down after. A PORT.A
module scanned before its supply is up does not answer.

### State that survives a reset

`applyCaps()` acts on the difference between the wanted set and `_active`, and
treats `_active = 0` as all hardware off. That assumption fails for state that
outlives the ESP32.

The M5PM1 PMIC keeps the speaker amplifier bit (register `0x11` bit 3) across
an ESP32 reset. A beep in one session therefore leaves the amplifier on at the
next boot. `ServiceHub::begin()` drives the amplifier down explicitly.

It also drives G46, the infrared LED, low, because M5Unified leaves it high.
Any new peripheral whose state survives a reset, or any pin a library leaves
driven, needs the same treatment.

Acquiring `Cap::Ir` drives the amplifier down again. A failed speaker start
leaves the amplifier raised while `AudioService` records it as off.

### A peripheral implies its rail

`Cap::PortA` and `Cap::Ir` imply `Cap::Ext5V`, because their hardware runs on
that rail. PORT.A's red wire is the EXT_5V rail. Without the implication a scan
finds an unpowered module, and the app reports a wiring fault that does not
exist.

### A capability can be held part of the time

An app that needs a peripheral only some of the time calls
`apps().requestCaps(extra)`. Examples are audio the user can switch off and a
radio used on one screen.

The next app start restores the declared set, so a forgotten release cannot
carry a peripheral into another app.

### M5Unified configures audio and the hub starts it

[main.cpp](../../src/main.cpp) keeps `cfg.internal_spk` and `internal_mic`
true. `M5.begin()` then configures the speaker and microphone without starting
them, and `ServiceHub` still claims power on demand.

If they are false, the I2S pins are never set. A later `Speaker.begin()` then
makes no sound and reports no error.

## Sensors register themselves too

Each PORT.A part has a sensor driver in `src/sensors/`, in a second registry
shaped like the app registry. A driver is one file ending in
`SD_REGISTER_SENSOR`.

The SENSORS app pages through the drivers that found their hardware. The layer
ships on `main`, with the PORT apps.

`SensorRegistry::identify()` treats an I2C address as a guess, since 0x68 is an
accelerometer on one module and a clock on another. Where a part has an
identity register, the registry reads it, and the driver is built only when the
value matches. The screen shows a part without one as identified "by address",
in those words.

A driver includes `services/PortService.h` and `mathx/`, and only apps include
`sensors/Sensor.h`. [How to add a sensor](../how-to/add-a-sensor.md) gives the
steps.

## Console pages register themselves too

In the web console, `src/web/` owns the socket, the captive portal and one
stylesheet. A page is a function beside the feature whose data it shows, in a
file ending in `SD_REGISTER_PAGE`.

Routes, buttons and footer links all come from that registry. Deleting a
feature's directory therefore removes its pages and every link to them.

The front page belongs to the base. `web/IndexPage.cpp` serves the stick's raw
readings and a button for every registered page, so a firmware with no apps
still serves a page to a phone.
[How to add a page to the console](../how-to/add-a-console-page.md) gives the
steps.

## AppManager owns the frame

`AppManager` owns a single `ui::Canvas` (a 16-bit `M5Canvas`, 240×135 ≈ 64 KB,
allocated in internal SRAM with a PSRAM fallback). Apps draw into it and never
to the panel. Each frame, `AppManager`:

1. clears the canvas,
2. draws the status bar (title, badge, battery),
3. calls `app->onDraw(canvas)`,
4. draws the footer hints and any toast,
5. pushes the whole sprite to the panel at once.

Portrait and landscape need the same number of bytes. A rotation change
therefore frees and reallocates a block of the same size and does not fragment
the heap.

### Presentation is the app's, until the next app starts

`setRotation()` and `setChrome()` let an app adapt to how the stick is
held. Both are temporary overrides.
`startApp()` restores the declared rotation and the chrome for the next app.

Apps call them from `onTick`, never from `onDraw`. A rotation change
reallocates the frame buffer, and doing it mid-frame pushes a buffer in the
wrong shape for the panel.

## Scheduling

Each app sets `tickHz` and `drawHz` separately. The level ticks at 200 Hz,
above the BMI270's output rate, and draws at 25 Hz. A menu can tick and draw at
20 Hz.

`onTick` receives the measured elapsed microseconds, not the nominal period.

`AppInfo::cpuMhz` sets the core clock. `startApp()` applies it on every app
start, before the capabilities. One tool's clock therefore never carries into
the next and never changes under a radio that has just started.

`startApp()` also resets the IMU to `ImuService::kDefaultHz`, so an app that
raises the rate need not restore it.

The launcher, HELP and GAMES use 160 MHz and idle at 27.6 mA, against 32.9 mA
at 240 MHz. APB stays at 80 MHz on the S3 at any core clock, so display SPI and
I2S timing do not change.

The main loop runs on one thread and uses no locks. An app that needs
concurrency can start its own FreeRTOS task.

### Drawing can be suspended

`AppManager::suspendDrawing()` stops frame pushes for a given duration. It
keeps display SPI traffic out of a measurement, and stops a frame push from
costing samples.

An app that re-arms it every tick until a condition is met freezes the panel
with no error and no log. Code that re-arms it therefore needs a deadline.

### The backlight comes down on its own

The panel is the largest single load on the 250 mAh cell. By default
`AppManager` dims it after 30 seconds idle and blanks it after two minutes.
SYSTEM's SCREEN page sets both times, and an app can set its own dim time in
`AppInfo::dimAfterSec`.

On wake the panel returns to the brightness it had before the dim.

Dimming and blanking affect only the panel. The app keeps running with all its
capabilities and gets no notice, so a recording, a log or the web server
continues. Blanking stops the 64 KB frame push over SPI.

`MoodService` keeps the idle clock. A press resets it. The press that wakes a blanked panel only wakes it and
does not reach the app, so pressing A to check a recording does not stop it.

## Input uses one grammar

The stick has two buttons. `InputService` runs a state machine on M5Unified's
debounced button state and fixes one gesture grammar for the whole device. The
[app reference](../reference/app.md#input-events) lists the gestures.

The framework synthesises `Back` from a held B and `Menu` from A and B
together. `AppManager` handles them when the app does not consume them, so the
user can always leave an app.

Events go through a queue. An app can therefore be destroyed mid-gesture
without an event reaching the destroyed object.

## Persistence is namespaced

`Settings` wraps NVS and uses the app's `AppInfo::id` as the namespace, so apps
cannot share a key or corrupt each other's state.

`Settings` checks each blob's length, and each record carries a magic number
and a version. A struct that changes shape is therefore ignored and not
misread.

## Maths the screen cannot prove lives in mathx

Sensor conversions live in `mathx/SensorMath` and have unit tests on the host.
A wrong conversion prints a plausible number with no sign of error, so only a
test catches it.

## Testing

`mathx/` holds the code whose correctness the screen cannot show. Its tests run
on the host:

```bash
pio test -e native
```

The inclinometer suite checks the claims the level app makes:

- flip calibration recovers a known bias and scale;
- the reversal method separates instrument error from surface slope;
- the protractor result does not depend on the rotation axis;
- end to end, bias, scale error, misalignment and noise together stay within a
  tenth of a degree.
