# Theme

The whole device uses one palette, defined in
[src/ui/Theme.h](../../src/ui/Theme.h). Apps refer to colours by role, so new
apps match the rest and a restyle is one edit.

## Palette

| Role | Hex | Where it is used |
|---|---|---|
| `kBg` | `#0A0C10` | The ground: near-black, slightly cool. |
| `kSurface` | `#161A22` | Panels, vials, the selected row. |
| `kLine` | `#2A313D` | Hairlines, ticks, rules. |
| `kText` | `#E6EDF3` | Anything to be read. |
| `kDim` | `#7D8590` | Labels and secondary readings. |
| `kFaint` | `#4A525E` | The line under a row, units, things present but not wanted. |
| `kAccent` | `#FFB300` | Sonic amber, the device's own colour. |
| `kCyan` | `#39C5CF` | The default accent an app takes. |
| `kOk` | `#3FB950` | Running, armed, passed. |
| `kWarn` | `#D29922` | A setting that costs something, a reading near a limit. |
| `kErr` | `#F85149` | A fault, a refusal, a confirmation about to delete. |

The six greys and the three status colours come from GitHub's Primer dark
palette. Amber and cyan are this project's own.

## Colour rules

- **An app declares one `accent`** in its `AppInfo`, and the framework tints
  the app's chrome with it. Most apps use `kCyan`.
- **Amber belongs to the device.** An app needs a reason to use it as its
  accent. Used often, it stops reading as an accent.
- **Each region has one accent carrier:** the hairline under the status bar,
  and the bar down the left of the selected list row. The status bar title is
  amber on every screen. The text around them stays on the grey ramp.
- **The status colours carry meaning.** `kOk` means a thing is running, `kWarn`
  that a reading or a setting carries a cost, and `kErr` that something failed
  or is about to be destroyed. Use them only for those states.
- **Use a role for every colour in an app.**
- **Blend a measurement between two roles with `mix565()`.** It interpolates
  each channel separately.
  Interpolating the packed RGB565 value carries the green field's low bits into
  red.
- **A chip or a toast picks its text colour from its fill**, so a dark fill
  still gets readable text. The rule is in `mathx/Contrast.h`.

Two cases use colours outside the palette, and a comment states what such
colours mean:

- A data colormap, such as a blue-to-red spectrum, carries a reading that
  eleven roles cannot express.
- A game may colour by value, as DIVERS colours an alien by its points.

## Type

| Font | Use |
|---|---|
| `Font0` | Most text. It advances six pixels a glyph, so a line holds about forty characters. |
| `Font2` | Row titles and anything the eye should find first. |
| `FreeSansBold` | A single readout, the main number of the tool. |

A typical screen has many small labels around one large number.

Every string is drawn into 240 pixels, and a longer one is clipped without
warning. The debug build logs any string wider than the panel as it is drawn.

## Chrome

| Element | Size |
|---|---|
| Status bar | 14 px |
| Footer | 12 px |
| Rows left for the app | 109 of 135 |
| List row | 26 px, with its text inset 10 px from the left |
| Row with a subtitle | Title centred on 9 px, subtitle on 19 px |

The status bar shows the app's title, an optional badge and the battery. The
footer shows up to two hints naming what A and B do now.

Both lines of a list row are fixed, so rows stay aligned as fonts change. The
metrics are in `Theme.h` beside the palette.

An app that needs the whole panel, such as DIVERS, sets `fullscreen` and draws
all of it.

## External content

Project material outside the firmware uses the same roles: web pages, release
graphics and diagrams. It is dark only, and amber is kept for the project's
name.

Pages lift the grey ramp one step to ease long reading. Amber, cyan and the
status colours keep their device values.

| Role | Device | Pages |
|---|---|---|
| `kBg` | `#0A0C10` | `#16191F` |
| `kSurface` | `#161A22` | `#1F232B` |
| `kLine` | `#2A313D` | `#333A46` |
| `kText` | `#E6EDF3` | `#E2E8EE` |
| `kDim` | `#7D8590` | `#8D96A0` |
| `kFaint` | `#4A525E` | `#5C6572` |

Pages set headings and buttons in Jersey 20, and text in Chakra Petch. The site
serves both from its own files.

A screen is shown as a redraw of its draw code at a whole-number scale. It
keeps its own `kBg`, so it reads as the panel set into the page.

The project has two marks:

- **The status bar**, with STICKDRIVER in amber, heads each web page and is the
  favicon.
- **The text-block mark** draws Font0 with half blocks, two pixel rows a line.
  It opens the README and the serial log, and the boot screen draws the same
  mark in pixels.
