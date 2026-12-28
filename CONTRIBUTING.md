# Contributing

## Apps

An app is one directory under `src/apps/` and changes no file outside it. Open
a pull request with the directory and, if it has hardware-free logic worth
checking, a `test/test_<name>/` beside it that passes on `pio test -e native`.

Read [docs/writing-apps.md](docs/writing-apps.md) first. Declare the hardware
your app uses in `AppInfo::needs`. Keep its maths in a file that compiles
without Arduino, so the host tests can reach it.

## The base

An export from a private tree generates `src/core/`, `src/ui/`,
`src/services/`, `src/sensors/`, `src/mathx/`, `src/web/` and the apps that
ship with the base.
The next release replaces a commit made to those files here.

Send changes to them as a pull request anyway. They are applied to the private
tree and come back in the next export. The export writes and removes only the
files it publishes, so files it does not publish, such as a community app, stay
as they are.
