# Get started with StickDriver

In this tutorial we flash StickDriver onto a StickS3, move around with its two
buttons and take a first reading with LEVEL.

## Before you begin

- An M5Stack StickS3.
- A USB-C cable.
- Chrome or Edge on a computer.

## Step 1: Flash the firmware

1. Open the [browser flasher](https://dontseyit.github.io/stickdriver/#flash).
2. Connect the stick over USB-C.
3. Press the install button and select the stick's port.
4. The installer asks whether to erase the device. This is a first install, so
   erase it.

When the installer finishes, the stick shows the launcher:

![The launcher](../../site/screens/launcher.svg)

If the screen stays dark, click the side button once. If no port appears, see
[Troubleshooting](../reference/troubleshooting.md).

## Step 2: Move through the launcher

A is the wide button below the screen. B is the button on the right side.

Press B a few times. The cursor moves down the list, one app for each press.

Notice the footer. It reads `A open` and `B next`. On every screen it names
what the two buttons do there.

## Step 3: Open LEVEL

Press B until the cursor is on LEVEL, then press A.

![The LEVEL screen](../../site/screens/level.svg)

Lay the stick flat on a table and leave it alone. After a moment `STABLE`
lights and the reading shows two decimals. Tilt the stick, and the reading
follows.

## Step 4: Zero to the table

Rest the stick on the table again and press A. A message says
`zeroed to surface`, and the reading now counts from the table's own slope.

Now hold A. The message says `zero cleared - gravity`, and the reading counts
from true level again.

Notice that a click and a hold of the same button do different things. Every
app works this way: a click is the main action and a hold is the second.

## Step 5: Change screens, then go back

Press B. The screen changes to PROTRACTOR. Press B again for ROTATION, and once
more for LEVEL.

Now hold B. The launcher returns. Holding B goes back in every app.

## Step 6: Read an app's HELP page

Open HELP, the last row of the launcher. The first page is the button table.

Press B to turn the pages until LEVEL appears. Its page says what the app is,
how to use it and what to watch for.

## What you've done

You flashed the firmware, opened an app from the launcher, took a reading,
zeroed it and came back. You also know where each app explains itself.

## Next steps

- [Calibrate the level](../how-to/calibrate-the-level.md), so it reads to
  about 0.1°.
- [Connect a phone](../how-to/connect-a-phone.md) and
  [write a note](../how-to/write-a-note.md).
- Look up the other apps in the [reference](../README.md#reference).
