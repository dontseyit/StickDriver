# How to add a sensor

A part on PORT.A needs a sensor driver: one file in `src/sensors/`. The
SENSORS app picks the driver up with no other change.

## 1. Describe the part

```cpp
constexpr SensorInfo kInfo{
    .name  = "QMP6988",
    .what  = "barometric pressure",
    .addr  = {0x70, 0x56},   // the addresses it can appear on, two at most
    .hasId = true,           // and how it proves it is really there
    .idReg = 0xD1,
    .idVal = 0x5C,
};
```

Set `hasId` only where the part has an identity register. Without one, the
screen reports the part as identified by address.

## 2. Write the driver

```cpp
class Qmp6988Sensor : public SensorDriver {
public:
    bool begin(PortService&, uint8_t addr) override;      // configure it
    void poll(PortService&, uint32_t nowMs) override;     // no blocking waits
    int  readings(Reading* out, int max) const override;  // three at most
    bool valid() const override;                          // false if unsure
};

SD_REGISTER_SENSOR(Qmp6988Sensor, kInfo)
```

- Take the register sequence from the vendor's own driver, and name the source
  in a comment. Deviate only with a reason stated in a comment, as the SHT3x
  driver does twice.
- Return from `poll()` without blocking. A part that needs 15 ms between
  command and result records the wait in its own state and returns, without
  calling `delay()`. `begin()` runs once and may block.
- Make `valid()` return false when unsure. If the part offers a checksum or a
  status bit, check it. The screen then shows `---` in place of the reading.

## 3. Put the arithmetic in mathx

Write the conversions in `mathx/SensorMath` and test them on the host, in
`test/test_sensors/`.

## 4. Build and check

```bash
pio test -e native
pio run -e sticks3 -t upload
```

Plug the part into PORT.A and open SENSORS. The part has a page of its own.

[`src/sensors/Qmp6988Sensor.cpp`](https://github.com/dontseyit/stickdriver/blob/main/src/sensors/Qmp6988Sensor.cpp)
on `main` is the complete driver.
