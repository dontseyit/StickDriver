# Writing an app

An app is one directory under `src/apps/`, and adding it changes no other file
in the tree. A small app is a single `.cpp` in that directory.

```cpp
// src/apps/ruler/RulerApp.cpp
#include "core/App.h"
#include "services/ServiceHub.h"
#include "ui/Widgets.h"

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "ruler",              // stable; also the NVS namespace (<=15 chars)
    .title    = "RULER",              // shown in the launcher
    .subtitle = "on-screen scale",
    .group    = "MEASURE",            // launcher grouping / sort key
    .needs    = Cap::Display,         // acquired before onStart()
    .rotation = 1,                    // 0/2 portrait 135x240, 1/3 landscape 240x135
    .tickHz   = 30,
    .drawHz   = 30,
    .accent   = ui::theme::kCyan,

    // Its page in HELP. Three short strings; leave them out and the tool is
    // simply absent from HELP rather than listed with nothing under it.
    .what     = "An on-screen scale, in millimetres and inches.",
    .how      = "A switches units. B changes the zero.",
    .care     = "Calibrate against something known once: panels differ.",
};

class RulerApp : public App {
public:
    void onStart() override {}
    void onStop()  override {}

    bool onEvent(const InputEvent& ev) override {
        if (ev.click(Btn::A)) { /* … */ return true; }
        return false;                 // let Back and Menu reach the shell
    }

    void onTick(uint32_t dtUs) override {}

    void onDraw(ui::Canvas& c) override {
        c.textAt(c.w() / 2, 60, "hello", ui::theme::kText,
                 &fonts::FreeSansBold12pt7b, middle_center);
    }

    const char* hintA() const override { return "A mark"; }
    const char* hintB() const override { return "B mode"; }
};

}  // namespace

SD_REGISTER_APP(RulerApp, kInfo)

}  // namespace sd
```

After you build and flash, the app appears in the launcher.

---

## Rules

**Declare hardware in `AppInfo::needs`.** `ServiceHub` starts and stops
peripherals and resolves the conflicts between them. Do not call
`M5.Speaker.begin()`, `M5.Power.setExtOutput()` or similar from an app, because
that bypasses those rules and can break another app. For a peripheral with no
`Cap` bit yet, add the bit and its rules to `ServiceHub`.

**Consume `Back` only to leave a sub-screen.** Return `false` from `onEvent` to
let the shell close your app. While a sub-screen of your own is open, consume
`EvType::Back` and pop that sub-screen.

**Give a list the launcher's keys.** Pass its events to `ui::ListMenu::handle()`:
B moves on, a held A moves back and an A click opens. Use keys of your own only
where B or a held A already does something else.

**Draw the whole frame, every frame.** The shell clears the canvas before each
`onDraw`, so nothing from the previous frame remains.

**Change state in `onTick` or `onEvent`, never in `onDraw`.** A state change
inside `onDraw` can produce a frame drawn half from one screen and half from the
next.

**Take every colour from the palette.** The roles are in [theme.md](theme.md),
and an app declares one `accent` of its own.

**Put non-obvious maths in `mathx/` and write host tests for it.** `mathx/`
includes no Arduino headers. Do this whenever the screen alone cannot show that
your app is correct.

**Persist through `Settings`**, keyed by your `AppInfo::id`. Version your blobs
with a magic number so `Settings` ignores an old record instead of misreading
it. Start the struct with `magic` and `version` fields and read it with
`Settings::getRecord()`.

**Write your HELP page.** Fill in `what`, `how`, and in `care` the one thing the
user must watch for. HELP renders whatever the registry holds, so there is no
list to edit. The three fields share nine lines of the panel. Check the fit with
`python3 tools/help_fit.py`, which wraps each field as HELP draws it.

## Sub-screens

For more than one view, switch on an enum inside `onDraw` / `onEvent`, as
`SystemInfoApp` does with its four pages. Register a second
app only for a separate tool with its own launcher entry. `AppManager::launch()`
keeps a navigation stack six deep.

## Tools inside tools

A tool listed inside another tool, such as a game in GAMES, names its parent in
its own `AppInfo`:

```cpp
    .parent = "games",
```

The launcher skips any app with a parent, and the parent lists every app that
names it. The new tool is still one directory, and GAMES needs no edit. A child
app declares its own hardware and has its own HELP page and settings. Back
inside it returns to the parent through `AppManager`'s navigation stack.

## Timing

Set `tickHz` above the rate of whatever you sample, so no sample is missed. Set
`drawHz` to what the eye needs, usually far less. The level ticks at 200 Hz and
draws at 25.

## Chrome

The shell draws the status bar and footer. Your app supplies their content:

- `hintA()` / `hintB()` return the footer hints. Update them with your state so
  they always name what the buttons do.
- `badge()` / `badgeColour()` return a short status tag such as `REC`, `CAL` or
  `HOLD`.
- `apps().toast("saved", ui::theme::kOk)` shows a transient message.

Set `AppInfo::fullscreen = true` to hide both and draw on all 240×135 pixels.

## Adding a sensor

Each PORT.A part needs a sensor driver, one file in `src/sensors/`. The
SENSORS app picks it up with no other change:

```cpp
constexpr SensorInfo kInfo{
    .name  = "QMP6988",
    .what  = "barometric pressure",
    .addr  = {0x70, 0x56},   // the addresses it can appear on, two at most
    .hasId = true,           // and how it proves it is really there
    .idReg = 0xD1,
    .idVal = 0x5C,
};

class Qmp6988Sensor : public SensorDriver {
public:
    bool begin(PortService&, uint8_t addr) override;      // configure it
    void poll(PortService&, uint32_t nowMs) override;     // no blocking waits
    int  readings(Reading* out, int max) const override;  // three at most
    bool valid() const override;                          // false if unsure
};

SD_REGISTER_SENSOR(Qmp6988Sensor, kInfo)
```

[`src/sensors/Qmp6988Sensor.cpp`](https://github.com/dontseyit/stickdriver/blob/main/src/sensors/Qmp6988Sensor.cpp)
on `main` is the complete driver. Follow four rules:

1. **Put the arithmetic in `mathx/SensorMath` and test it on the host.** A
   wrong conversion prints a plausible number indefinitely, and only a test
   catches it. The tests are in `test/test_sensors/`.
2. **Take the register sequence from the vendor's own driver**, and name the
   source in a comment. Deviate only with a reason stated in a comment, as the
   SHT3x driver does twice.
3. **Return from `poll()` without blocking.** A part that needs 15 ms between
   command and result records the wait in its own state and returns, without
   calling `delay()`. `begin()` runs once and may block.
4. **Make `valid()` return false when unsure.** If the part offers a checksum
   or a status bit, check it and return false when it fails. The screen then
   shows `---` in place of the reading.

Set `hasId` only where the part has an identity register. Without one, the
screen reports the part as identified by address.

## Adding a page to the console

A feature with more to show than the 240×135 panel holds can add a web page
beside its own code. CONSOLE serves it with no edit:

```cpp
void notesPage(Page& p) {
    p.open();                       // the document and the shared stylesheet
    p.out().put("<h1>NOTES</h1>");  // the heading is yours, so it can be dynamic
}

constexpr PageInfo kNotesPage{
    .path   = "/notes",
    .method = Method::Get,
    .title  = "NOTES",                          // the browser tab
    .nav    = "the notes it is holding",        // its button on the front page
    .note   = kNotesNote,                       // what it says about itself
    .css    = kNotesCss,                        // rules only this page needs
    .fn     = notesPage,
};

SD_REGISTER_PAGE(NotesPage, kNotesPage)
```

[`src/apps/notes/NotesPages.cpp`](https://github.com/dontseyit/stickdriver/blob/main/src/apps/notes/NotesPages.cpp)
on `main` is the complete page, with a form and two POST targets. Deleting the file removes the route, the button and the footer link.
Follow four rules:

1. **Use the feature's own path for everything it owns**, such as `/notes` with
   `/notes/add` and `/notes/del` under it. The root belongs to the base's front
   page, `web/IndexPage.cpp`. The captive portal redirects every request there.
2. **Set `nav` only for a page a person navigates to.** A POST target, a CSV or
   a PNG leaves `nav` null; link to it from the page above.
3. **Share data through a service, never through the app.** NOTES reads
   `services/NoteStore.h`, and its pages write to it. Only one app runs at a
   time, so a page cannot query the app.
4. **Use `css` for rules only this page needs.** Put a rule that two pages need
   in the shared frame in `web/Console.cpp`.

`putf()` formats into a 512-byte line and silently truncates longer output.
Write long text with `put()`, and pass anything from outside the page through
`escaped()`.
