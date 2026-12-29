---
name: new-app
description: Add a new app to the StickDriver firmware. Use when asked to create, scaffold or start an app, tool, game or console page for the StickS3 in this repository.
---

# Add an app

Follow these steps in order. `AGENTS.md` holds the commands and the writing
style.

1. Read `docs/reference/app.md` in full. It holds the app contract and the
   rules. `docs/tutorials/first-app.md` holds a complete small app.
2. Choose an id: lowercase, 15 characters at most. It names the directory
   `src/apps/<id>/` and the app's settings namespace.
3. List the hardware the app uses. Find each `Cap` bit in `src/core/Caps.h`,
   and read `docs/reference/capabilities.md` for the conflicts.
4. Write `src/apps/<id>/<Name>App.cpp`, starting from the app in the tutorial. Fill every `AppInfo`
   field, including `what`, `how` and `care` for HELP.
5. Move logic that the screen cannot prove into `src/mathx/<Name>.h` and
   `.cpp`. Include no Arduino header there.
6. Add `test/test_<id>/test_main.cpp` for that logic. Copy the structure of
   `test/test_listwindow/test_main.cpp`.
7. To show more than the panel holds, add a console page beside the app. See
   `docs/how-to/add-a-console-page.md`.
8. Run `python3 tools/help_fit.py`, `pio test -e native` and
   `pio run -e sticks3`. Fix every failure.
9. Report what you built. List what the user must check on the device: the
   layout, both buttons, the footer hints and each hardware reading.

Leave the other apps and the base unchanged. To list the app inside a folder
app, set `.parent` to the folder's id.
