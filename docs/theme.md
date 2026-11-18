# Theme

The whole device uses one palette, defined in [src/ui/Theme.h](../src/ui/Theme.h).
Apps refer to colours by role, so new apps match the rest and a restyle is one
edit.

## The palette

| Role | Hex | Where it is used |
|---|---|---|
| `kBg` | `#0A0C10` | the ground: near-black, slightly cool |
| `kSurface` | `#161A22` | panels, vials, the selected row |
| `kLine` | `#2A313D` | hairlines, ticks, rules |
| `kText` | `#E6EDF3` | anything to be read |
| `kDim` | `#7D8590` | labels and secondary readings |
| `kFaint` | `#4A525E` | the line under a row, units, things present but not wanted |
| `kAccent` | `#FFB300` | sonic amber, the device's own colour |
| `kCyan` | `#39C5CF` | the default accent an app takes |
| `kOk` | `#3FB950` | running, armed, passed |
| `kWarn` | `#D29922` | a setting that costs something, a reading near a limit |
| `kErr` | `#F85149` | a fault, a refusal, a confirmation about to delete |

The six greys and the three status colours come from GitHub's Primer dark
palette. Amber and cyan are this project's own.

Amber is the device's identity colour. Use it sparingly, or it stops reading as
an accent.

## What an app picks

An app declares one `accent` in its `AppInfo`, and the framework tints the
app's chrome with it. Most apps use `kCyan`. Amber belongs to the device, so an
app needs a reason to use it as its accent.

Each region has one accent carrier: the hairline under the status bar, and the
bar down the left of the selected list row. The status bar title is amber on
every screen. The text around them stays on the grey ramp.

The status colours carry meaning. `kOk` means a thing is running, `kWarn` that a
reading or a setting carries a cost, and `kErr` that something failed or is
about to be destroyed. Use them only for those states.

A chip or a toast picks its text colour from its fill, so a dark fill still gets
readable text. The rule is in `mathx/Contrast.h`.

Use a role for every colour in an app. Blend a measurement between two roles
with `mix565()`, which interpolates each channel separately. Interpolating the
packed RGB565 value carries the green field's low bits into red.

Two cases use colours outside the palette. A data colormap, such as a
blue-to-red spectrum, carries a reading that eleven roles cannot express. A game
may colour by value, as DIVERS colours an alien by its points. State in a
comment what such colours mean.

## Type

`Font0` sets most text. It advances six pixels a glyph, so a line holds about
forty characters. `Font2` sets row titles and anything the eye should find
first. The large `FreeSansBold` faces are for a single readout, the main number
of the tool.

A typical screen has many small labels around one large number.

Every string is drawn into 240 pixels, and a longer one is clipped without
warning. The debug build logs any string wider than the panel as it is drawn.

## Chrome

The framework owns a 14 px status bar and a 12 px footer, so an app draws into
109 of the 135 rows. The bar shows the battery, the time the app has been open
and an optional badge. The footer shows up to two hints naming what `A` and `B`
do now.

A list row is 26 px with its text inset 10 px from the left. A row with a
subtitle centres the title on 9 px and the subtitle on 19 px. Both lines are
fixed, so rows stay aligned as fonts change. The metrics are in `Theme.h`
beside the palette.

An app that needs the whole panel, such as DIVERS, sets `fullscreen` and draws
all of it.

## External content

Use the same roles for project material outside the firmware, such as web
pages, release graphics and diagrams. Make it dark only, and keep amber for the
project's name.

Pages lift the grey ramp one step to ease long reading.
Amber, cyan and the status colours keep their device values.

| Role | Device | Pages |
|---|---|---|
| `kBg` | `#0A0C10` | `#16191F` |
| `kSurface` | `#161A22` | `#1F232B` |
| `kLine` | `#2A313D` | `#333A46` |
| `kText` | `#E6EDF3` | `#E2E8EE` |
| `kDim` | `#7D8590` | `#8D96A0` |
| `kFaint` | `#4A525E` | `#5C6572` |

Show a screen as a redraw of its draw code at a whole-number scale. Keep its
own `kBg`, so it reads as the panel set into the page.

The project has two marks. The status bar, with STICKDRIVER in amber, heads each
web page and is the favicon. The text-block mark draws Font0 with half blocks,
two pixel rows a line. It opens the README and the serial log, and the boot
screen draws the same mark in pixels.
