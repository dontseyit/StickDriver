# App reference

An app is a class derived from `sd::App`, a static `AppInfo` and one
registration line. It lives in one directory under `src/apps/`.
[`src/core/App.h`](../../src/core/App.h) holds the declarations.

## AppInfo

| Field | Default | Meaning |
|---|---|---|
| `id` | `""` | Stable identifier. It is also the NVS namespace, so it holds 15 characters at most. |
| `title` | `""` | The name the launcher shows. |
| `subtitle` | `""` | A one-line description. |
| `group` | `"MISC"` | The kind of tool. HELP shows it. |
| `order` | 200 | The position in the launcher. Lower values come first, and equal values sort by title. |
| `parent` | `nullptr` | The id of the app that lists this one in place of the launcher. |
| `needs` | 0 | The [capabilities](capabilities.md) acquired before `onStart()`. |
| `rotation` | 1 | 0 or 2 is portrait, 135×240. 1 or 3 is landscape, 240×135. |
| `tickHz` | 30 | The rate of `onTick()`. |
| `drawHz` | 30 | The rate of `onDraw()`. |
| `cpuMhz` | 240 | The core clock while the app runs. |
| `dimAfterSec` | 0 | Seconds without a press before the panel dims. 0 uses the SCREEN setting. |
| `accent` | 0 | An RGB565 accent from the [palette](theme.md). 0 uses the theme default. |
| `fullscreen` | `false` | Hides the status bar and the footer, so the app draws all 240×135 pixels. |
| `what`, `how`, `care` | `nullptr` | The app's HELP page. |

### order

Tools are numbered in tens, so a tool can move without renumbering its
neighbours. The default puts a new tool after the numbered tools and before
HELP, which is always last.

### parent

The launcher skips an app with a parent, and the parent lists every app that
names it. Each game sets `.parent = "games"`. The new tool is still one
directory, and GAMES needs no edit.

A child app declares its own hardware and has its own HELP page and settings.
Back inside it returns to the parent.

### tickHz and drawHz

Set `tickHz` above the rate of whatever the app samples, so no sample is
missed. Set `drawHz` to what the eye needs, usually far less.

### cpuMhz

A tool that draws a list and waits for a press can set 160 to draw less
current. Keep 240 for compute-bound work.
[Architecture](../explanation/architecture.md#scheduling) gives the figures.

### what, how and care

HELP shows the three strings for every registered app: what the tool is, how to
use it, and the one thing the user must watch for. An app that leaves them out
is absent from HELP.

The three share nine lines of the panel. `python3 tools/help_fit.py` wraps each
field as HELP draws it and reports a page that does not fit.

## App

| Member | When the shell calls it |
|---|---|
| `onStart()` | Once, after the app's capabilities are acquired. |
| `onStop()` | Once, before its capabilities are released. Persist state here. |
| `onEvent(ev)` | For one input gesture. Return `true` to consume it. |
| `onTick(dtUs)` | At `tickHz`. `dtUs` is the measured time since the last tick, in microseconds. |
| `onDraw(canvas)` | At `drawHz`. The canvas is already cleared. |
| `hintA()`, `hintB()` | For the footer hints. Return `nullptr` for none. |
| `badge()`, `badgeColour()` | For a short tag in the status bar, such as `REC`, `CAL` or `HOLD`. |

## Registration

End the app's `.cpp` with:

```cpp
SD_REGISTER_APP(MyApp, kInfo)
```

## Input events

| Gesture | Event | Test |
|---|---|---|
| A click | `Click` | `ev.click(Btn::A)` |
| A hold | `LongPress`, then `Repeat` while held | `ev.longPress(Btn::A)` |
| B click | `Click` | `ev.click(Btn::B)` |
| B hold | `Back` | `ev.type == EvType::Back` |
| A and B together | `Menu` | `ev.type == EvType::Menu` |

The shell handles a `Back` or `Menu` that the app does not consume. An
unconsumed `Back` closes the app.

## Shell calls

`apps()` returns the shell.

| Call | What it does |
|---|---|
| `apps().toast(msg, colour, ms)` | Shows a message over the app, for 1200 ms by default. A fullscreen app shows none. |
| `apps().requestCaps(extra)` | Acquires capabilities beyond the declared set. Pass 0 to return to the declared set. The next app start restores it too. |
| `apps().launch(id)` | Opens another app. The navigation stack is six deep. |
| `apps().setRotation(r)` | Rotates the panel until the next app starts. Call it from `onTick`, never from `onDraw`. |
| `apps().setChrome(on)` | Shows or hides the status bar, the footer and any toast, until the next app starts. |
| `apps().suspendDrawing(ms)` | Stops frame pushes for `ms`. The app keeps ticking. |

## Settings

`Settings s(kInfo.id, readOnly)` opens the app's own NVS namespace.

[`src/services/Settings.h`](../../src/services/Settings.h) lists the calls.

- A setter returns `false` and logs a warning when the write fails.
- `getRecord(key, out, magic, version)` reads a record that starts with `magic`
  and `version` fields. It returns `false` unless the size, the magic and the
  version all match.

## Rules

1. **Declare hardware in `AppInfo::needs`.** `ServiceHub` starts and stops the
   peripherals and resolves their conflicts. Call no `M5.Speaker.begin()`,
   `M5.Power.setExtOutput()` or similar from an app: that bypasses those rules
   and can break another app. For a peripheral with no `Cap` bit,
   [add one](../how-to/add-a-peripheral.md).
2. **Consume `Back` only to leave a sub-screen.** While a sub-screen of your own
   is open, consume `EvType::Back` and close that sub-screen. Otherwise return
   `false`, so the shell closes the app.
3. **Give a list the launcher's keys.** Pass its events to
   `ui::ListMenu::handle()`: B moves on, a held A moves back and an A click
   opens. Use keys of your own only where B or a held A already does something
   else.
4. **Draw the whole frame, every frame.** The shell clears the canvas before
   each `onDraw`.
5. **Change state in `onTick` or `onEvent`, never in `onDraw`.** A state change
   inside `onDraw` can produce a frame drawn half from one screen and half from
   the next.
6. **Take every colour from the palette.** [Theme](theme.md) lists the roles.
7. **Put non-obvious maths in `mathx/`, with a host test.** `mathx/` includes
   no Arduino header. Do this whenever the screen alone cannot show that the
   app is correct.
8. **Persist through `Settings`.** Start a stored struct with `magic` and
   `version` fields, so an old record is ignored and not misread.
9. **Write the HELP page.** Fill in `what`, `how` and `care`.
10. **Name what the buttons do.** Update `hintA()` and `hintB()` with the app's
    state.
11. **Use one app for several views.** For more than one view, switch on an
    enum inside `onDraw` and `onEvent`, as `SystemInfoApp` does with its four
    pages. Register a second app only for a separate tool with its own launcher
    entry.
12. **Give `suspendDrawing()` a deadline.** Limit the hold, release the panel
    when the deadline passes, and show the reason on screen.
