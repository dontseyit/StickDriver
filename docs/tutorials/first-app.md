# Write your first app

In this tutorial we add an app called RULER to the launcher. We write one file,
build it and flash it four times. Each time the stick shows something new.

## Before you begin

- An M5Stack StickS3 on a USB-C cable.
- [PlatformIO](https://platformio.org/install/cli) installed.
- A clone of the `sandbox` branch, which holds the framework and the base apps:

  ```bash
  git clone -b sandbox https://github.com/dontseyit/stickdriver
  cd stickdriver
  ```

Check that the firmware builds and flashes before we change it:

```bash
pio run -e sticks3 -t upload
```

The stick restarts and shows the launcher.

## Step 1: Register an empty app

Create `src/apps/ruler/RulerApp.cpp`:

```cpp
#include "core/App.h"
#include "ui/Canvas.h"

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "ruler",
    .title    = "RULER",
    .subtitle = "my first app",
    .needs    = caps(Cap::Display),
    .accent   = ui::theme::kCyan,
};

class RulerApp : public App {};

}  // namespace

SD_REGISTER_APP(RulerApp, kInfo)

}  // namespace sd
```

Build and flash:

```bash
pio run -e sticks3 -t upload
```

The launcher now lists RULER. Open it with A: the status bar reads `RULER` and
the rest of the screen is empty. Hold B to return.

Notice that we edited no other file. The last line registered the app, and the
launcher lists whatever is registered.

## Step 2: Draw on the screen

Replace the empty class with one that draws:

```cpp
class RulerApp : public App {
public:
    void onDraw(ui::Canvas& c) override {
        c.textAt(c.w() / 2, c.h() / 2, "mm",
                 ui::theme::kText, &fonts::FreeSansBold12pt7b);
    }
};
```

Build and flash again, then open RULER. The screen shows `mm` in its centre.

Notice that we drew the whole frame and nothing else. The shell clears the
canvas before each `onDraw`, and it draws the status bar itself.

## Step 3: Answer a button

Give the app some state, and change it when A is clicked:

```cpp
class RulerApp : public App {
public:
    bool onEvent(const InputEvent& ev) override {
        if (ev.click(Btn::A)) {
            _inch = !_inch;
            return true;
        }
        return false;  // Back and Menu go to the shell
    }

    void onDraw(ui::Canvas& c) override {
        c.textAt(c.w() / 2, c.h() / 2, _inch ? "inch" : "mm",
                 ui::theme::kText, &fonts::FreeSansBold12pt7b);
    }

    const char* hintA() const override { return _inch ? "A mm" : "A inch"; }

private:
    bool _inch = false;
};
```

Build, flash and open RULER. Press A to change the text to `inch`, and again
for `mm`. The footer names what A does next.

Notice that holding B still leaves the app. We returned `false` for every event
we did not use, so the shell handled Back for us.

## Step 4: Write its HELP page

Add three strings to `kInfo`, after `.accent`:

```cpp
    .what     = "Shows a unit of length.",
    .how      = "A switches between mm and inch.",
    .care     = "It measures nothing yet.",
```

Check that they fit the panel:

```bash
python3 tools/help_fit.py
```

Build and flash. Open HELP and press B until RULER appears. The page shows the
three strings.

## What you've built

You have an app in one file. It declares the hardware it needs, draws a frame,
answers a button, names its button in the footer and explains itself in HELP.

## Next steps

- The [app reference](../reference/app.md) lists every `AppInfo` field, every
  callback and the rules an app follows.
- [Capabilities](../reference/capabilities.md) lists the hardware an app can
  ask for.
- [Architecture](../explanation/architecture.md) explains why adding an app
  changes no other file.
