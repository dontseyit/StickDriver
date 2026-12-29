# How to add a peripheral

An app reaches hardware through a capability. Add one when a peripheral has no
`Cap` bit yet. [Capabilities](../reference/capabilities.md) lists the bits and
rules that exist.

## 1. Add the bit

Add a bit to `Cap` in `src/core/Caps.h`.

## 2. Start and stop the hardware

Add a case to `ServiceHub::acquire()` and one to `ServiceHub::release()`.

A driver that only one app uses can belong to that app. The bit still carries
the rail and the conflicts.

## 3. Add its rules

Add the rules to `expandImplied()` in `src/core/Caps.cpp`:

- **Imply the rail the peripheral is powered from.** For hardware on a switched
  supply, set that supply's bit, as `Cap::PortA` sets `Cap::Ext5V`.
- **Clear the bit that loses a conflict.**

`expandImplied()` is a pure function. Add a case for the new rules to
`test/test_caps/` and run `pio test -e native`.

## 4. Make the reset state explicit

If the peripheral's state survives a reset, or a library leaves one of its pins
driven, drive it to its off state in `ServiceHub::begin()`.
[Architecture](../explanation/architecture.md#state-that-survives-a-reset)
gives the reason.
