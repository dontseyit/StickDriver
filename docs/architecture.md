# Architecture

StickDriver runs unrelated tools inside one shared shell. The architecture
follows one rule:

> **Adding a tool must not require touching a tool that already works.**

---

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
headers, so its tests run on the host (see [Testing](#testing)).

---

## 1. Apps register themselves

Each app registers itself by ending its `.cpp` with:

```cpp
SD_REGISTER_APP(MyApp, kInfo)
```

The macro constructs an `sd::AppRegistrar` at static-init time, and the
registrar adds the app's `AppInfo` and a factory to `AppRegistry`. The registry
keeps its storage in a function-local static, so the storage exists on first
use whatever the static-initialisation order.

Adding an app changes no existing file. There is no shared enum, switch
statement or launcher list to edit. The launcher lists whatever the registry
holds, and an app that names a `parent` appears in that parent's list instead,
as the games do in GAMES and CALIBRATION does in SYSTEM.

The factory builds an app on launch, and `AppManager` destroys it on exit. An
app that is not running uses only the memory of its `AppInfo`. Keep anything
that must survive exit in `Settings`.

## 2. Capabilities arbitrate the hardware

Several StickS3 peripherals conflict with one another:

- the microphone records nothing while the speaker amplifier is powered;
- PORT.A needs the `EXT_5V` rail, and M5Unified switches that rail off at boot;
- the infrared receiver reads nothing while the speaker amplifier is powered,
  and the infrared LED and receiver sit on `EXT_5V` too;
- the GPS unit uses PORT.A's two wires as a UART, so it and the I2C bus cannot
  be open together;
- WiFi and BLE share one 2.4 GHz front end, so running both halves each one's
  rate.

The capability rules also enforce Library Mode, the device-wide silence switch
on SYSTEM.
Each app declares the peripherals it needs, and the framework acquires them:

```cpp
.needs = Cap::Display | Cap::Imu,
```

`AppManager` passes that mask to `ServiceHub::applyCaps()` before `onStart()`
and clears it after `onStop()`. One function holds every conflict rule:

```cpp
CapMask expandImplied(CapMask want, bool libraryMode) {
    if (has(want, Cap::PortA)) want |= Cap::Ext5V;
    if (has(want, Cap::Ir))    { want |= Cap::Ext5V; want &= ~caps(Cap::Speaker); }
    if (has(want, Cap::Gps))   { want |= Cap::Ext5V; want &= ~caps(Cap::PortA); }
    if (has(want, Cap::Mic))   want &= ~caps(Cap::Speaker);
    if (libraryMode)           want &= ~caps(Cap::Speaker);
    if (has(want, Cap::WiFi))  want &= ~caps(Cap::Ble);
    return want;
}
```

A conflict removes the bit from the mask, so `_active` lists only peripherals
that started. When the user turns Library Mode off, the mask changes and the
next request starts the speaker.

`applyCaps()` releases before it acquires, so a conflicting peripheral is freed
before its replacement starts. `PowerService` refcounts `EXT_5V`, so one
consumer cannot switch the rail off while another still uses it. `applyCaps()`
sequences `EXT_5V` explicitly; other capabilities follow bit position.

A rail comes up before anything on it and goes down after. A PORT.A module
scanned before its supply is up does not answer.

**Release what you did not acquire.** `applyCaps()` acts on the difference
between the wanted set and `_active`, and treats `_active = 0` as all hardware
off. The M5PM1 PMIC keeps the speaker amplifier bit (register `0x11` bit 3)
across an ESP32 reset. A beep in one session therefore leaves the amplifier on
at the next boot.

`ServiceHub::begin()` drives the amplifier down explicitly. It also drives G46,
the infrared LED, low, because M5Unified leaves it high. Treat any new
peripheral whose state survives a reset, or any pin a library leaves driven, the
same way.

Acquiring `Cap::Ir` drives the amplifier down again. A failed speaker start
leaves the amplifier raised while `AudioService` records it as off.

**Imply the rail a peripheral is powered from.** `Cap::PortA` and `Cap::Ir`
imply `Cap::Ext5V`, because their hardware runs on that rail. PORT.A's red wire
is the EXT_5V rail. Without the implication a scan finds an unpowered module,
and the app reports a wiring fault that does not exist. For any capability on a
switched supply, add the implication to `expandImplied`.

**To add a peripheral**, add a bit to `Cap`, a case to
`ServiceHub::acquire`/`release`, and any conflict rule to `expandImplied`. A
driver that only one app uses can belong to that app. The bit still carries
the rail and the conflicts.

An app that needs a peripheral only some of the time calls
`apps().requestCaps(extra)`, for example for audio the user can switch off or a
radio used on one screen. The next app start restores the declared set, so a
forgotten release cannot carry a peripheral into another app. The level drops
the speaker this way when its tone is off.

Keep `cfg.internal_spk` and `internal_mic` true, as [main.cpp](../src/main.cpp)
does. `M5.begin()` then configures the speaker and microphone without starting
them, and `ServiceHub` still claims power on demand. If they are false, the I2S pins are
never set, and a later `Speaker.begin()` makes no sound and reports no error.

### Sensors register themselves too

Each PORT.A part has a sensor driver in `src/sensors/`, in a second registry
shaped like the app registry. A driver is one file ending in
`SD_REGISTER_SENSOR`. The SENSORS app pages through the drivers that found their
hardware. The layer ships on `main`, with the PORT apps.

`SensorRegistry::identify()` treats an I2C address as a guess, since 0x68 is an
accelerometer on one module and a clock on another. Where a part has an identity
register, the registry reads it, and the driver is built only when the value
matches. The screen shows a part without one as identified "by address", in
those words.

A driver includes `services/PortService.h` and `mathx/`, and only apps include
`sensors/Sensor.h`.

See [writing-apps.md](writing-apps.md#adding-a-sensor).

### Pages register themselves too

In the web console, `src/web/` owns the socket, the captive portal and one
stylesheet. A page is a function beside the feature whose data it shows, in a
file ending in `SD_REGISTER_PAGE`. Routes, buttons and footer links all come
from that registry, so deleting a feature's directory removes its pages and
every link to them.

The front page belongs to the base. `web/IndexPage.cpp` serves the device's raw
readings and a button for every registered page, so a firmware with no apps
still serves a page to a phone.

See [writing-apps.md](writing-apps.md#adding-a-page-to-the-console).

## 3. AppManager owns the frame

`AppManager` owns a single `ui::Canvas` (a 16-bit `M5Canvas`, 240×135 ≈ 64 KB,
allocated in internal SRAM with a PSRAM fallback). Apps draw into it and never
to the panel. Each frame, `AppManager`:

1. clears the canvas,
2. draws the status bar (title, badge, battery),
3. calls `app->onDraw(canvas)`,
4. draws the footer hints and any toast,
5. pushes the whole sprite to the panel at once.

Portrait and landscape need the same number of bytes, so a rotation change frees
and reallocates a block of the same size and does not fragment the heap.

### Presentation is the app's, until the next app starts

`setRotation()` and `setChrome()` let an app adapt to how the device is
held. Both are temporary overrides.
`startApp()` restores the declared rotation and the chrome for the next app.

Call them from `onTick`, never from `onDraw`. A rotation change reallocates the
frame buffer, and doing it mid-frame pushes a buffer in the wrong shape for the
panel.

## 4. Scheduling

Each app sets `tickHz` and `drawHz` separately. The level ticks at 200 Hz,
above the BMI270's output rate, and draws at 25 Hz. A menu can tick and draw at
20 Hz. `onTick` receives the measured elapsed microseconds, not the nominal
period.

`AppInfo::cpuMhz` sets the core clock. `startApp()` applies it on every app
start, before the capabilities, so one tool's clock never carries into the next
and never changes under a radio that has just started. It defaults to 240 MHz.
`startApp()` also resets the IMU to `ImuService::kDefaultHz`, so an app that
raises the rate need not restore it.

The launcher, HELP and GAMES use 160 MHz and idle at 27.6 mA instead of
32.9 mA. APB stays at 80 MHz on the S3 at any core clock, so display SPI and I2S
timing do not change.

`AppInfo::dimAfterSec` sets an app's own dim delay. The default, 0, uses the
device setting. See
[The backlight comes down on its own](#the-backlight-comes-down-on-its-own).

The main loop runs on one thread and uses no locks. An app that needs
concurrency can start its own FreeRTOS task.

`AppManager::suspendDrawing()` stops frame pushes for a given duration. Use it to
keep display SPI traffic out of a measurement, or to stop a frame push from
costing samples. An app that re-arms it every tick until a condition is met
freezes the panel with no error and no log.

Give any code that re-arms it a deadline. Limit the hold, release the panel when
the deadline passes, and show the reason on screen.

### The backlight comes down on its own

The panel is the largest single load on the 250 mAh cell. By default
`AppManager` dims it after 30 seconds idle and blanks it after two minutes.
SYSTEM's SCREEN page sets both times, and an app can set its own dim time in
`AppInfo::dimAfterSec`. On wake the panel returns to the brightness it had
before the dim.

Dimming and blanking affect only the panel. The app keeps running with all its
capabilities and gets no notice, so a recording, a log or the web server
continues. Blanking stops the 64 KB frame push over SPI.

`MoodService` keeps the idle clock. A press resets it. The press that wakes a blanked panel only wakes it and
does not reach the app, so pressing `A` to check a recording does not stop it.

## 5. Input uses one grammar

The device has two buttons. `InputService` runs a state machine on M5Unified's
debounced button state and fixes one gesture grammar for the whole device:

| gesture | meaning |
|---|---|
| `A` click | primary action, app-defined |
| `A` hold | secondary action, app-defined (auto-repeats) |
| `B` click | secondary / cycle, app-defined |
| `B` hold | **BACK** (enforced by the framework) |
| `A`+`B` together | **MENU** (enforced by the framework) |

The framework synthesises `Back` and `Menu`, and `AppManager` handles them when
the app does not consume them. The user can therefore always leave an app. Events
go through a queue, so an app can be destroyed mid-gesture without an event
reaching the destroyed object.

## 6. Persistence is namespaced

`Settings` wraps NVS and uses the app's `AppInfo::id` as the namespace, so apps
cannot share a key or corrupt each other's state. `Settings` checks each blob's
length, and each record carries a magic number and a version, so a struct that
changes shape is ignored instead of misread.

---

### Sensor conversions live in mathx

Sensor conversions live in `mathx/SensorMath` and have unit tests on the host.
A wrong conversion prints a plausible number with no sign of error, so only a
test catches it.

## Testing

`mathx/` holds the code whose correctness the screen cannot show. It has no
Arduino dependency, so its tests run on the host:

```bash
pio test -e native
```

The inclinometer suite checks the claims the level app makes:

- flip calibration recovers a known bias and scale;
- the reversal method separates instrument error from surface slope;
- the protractor result does not depend on the rotation axis;
- end to end, bias, scale error, misalignment and noise together stay within a
  tenth of a degree.

## Adding a tool

A tool is one directory under `src/apps/`. See
[writing-apps.md](writing-apps.md).
