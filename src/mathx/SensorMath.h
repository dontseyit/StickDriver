#pragma once
// -----------------------------------------------------------------------------
//  SensorMath: the conversions from a sensor's raw counts to readable units.
//
//  A driver that talks to the wrong register fails visibly: nothing
//  acknowledges and the screen says so. A driver with the wrong conversion
//  shows a plausible number that is wrong. The conversions therefore live
//  here, hardware-free, and the host tests check them.
//
//  The QMP6988 compensation is transcribed from M5Stack's own M5Unit-ENV
//  driver, shift for shift and constant for constant. It is a fixed-point
//  polynomial with intermediates in a dozen Q formats. The vendor's inline
//  comments about those formats do not match the arithmetic: the temperature
//  path claims to end in Q0 and is then divided by 256. The code is copied
//  exactly, and the tests pin what it does.
// -----------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

namespace sd::mathx {

// -----------------------------------------------------------------------------
//  SHT3x: Sensirion temperature and humidity
// -----------------------------------------------------------------------------

/// Sensirion's CRC-8: polynomial 0x31, initial value 0xFF, no final xor.
///
/// M5Stack's driver does not check it. The SHT3x driver here does, because a
/// user plugs and unplugs modules on the bus, and a corrupted transfer would
/// otherwise show as a plausible temperature.
uint8_t sht3xCrc(const uint8_t* data, size_t len);

/// Both scalings are from the SHT3x datasheet and M5's driver.
constexpr float sht3xTemperatureC(uint16_t raw) {
    return static_cast<float>(raw) * 175.0f / 65535.0f - 45.0f;
}
constexpr float sht3xHumidity(uint16_t raw) {
    return static_cast<float>(raw) * 100.0f / 65535.0f;
}

// -----------------------------------------------------------------------------
//  QMP6988: barometric pressure
// -----------------------------------------------------------------------------

/// Bytes read from the calibration block at 0xA0.
constexpr size_t kQmp6988CalBytes = 25;

/// Raw pressure and temperature are 24-bit unsigned with this bias removed.
constexpr int32_t kQmp6988Subtractor = 8388608;

/// The calibration coefficients after the vendor's scaling, ready to use.
struct Qmp6988Cal {
    int32_t a0  = 0;
    int32_t b00 = 0;
    int32_t a1  = 0;
    int32_t a2  = 0;
    int64_t bt1 = 0;
    int64_t bt2 = 0;
    int64_t bp1 = 0;
    int64_t b11 = 0;
    int64_t bp2 = 0;
    int64_t b12 = 0;
    int64_t b21 = 0;
    int64_t bp3 = 0;
};

/// Unpack the 25-byte calibration block and apply the vendor's scaling.
void qmp6988Calibrate(const uint8_t raw[kQmp6988CalBytes], Qmp6988Cal& out);

/// Compensated temperature, in 1/256 of a degree Celsius.
int16_t qmp6988CompensateT(const Qmp6988Cal& c, int32_t dt);

/// Compensated pressure, in 1/16 of a pascal. `tx` is qmp6988CompensateT for
/// the same sample: pressure depends on die temperature, so the two are always
/// read together.
int32_t qmp6988CompensateP(const Qmp6988Cal& c, int32_t dp, int16_t tx);

/// Assemble one of the sensor's 24-bit big-endian counts and remove the bias.
constexpr int32_t qmp6988Raw(uint8_t msb, uint8_t lsb, uint8_t xlsb) {
    return static_cast<int32_t>((static_cast<uint32_t>(msb) << 16) |
                                (static_cast<uint32_t>(lsb) << 8) | xlsb) -
           kQmp6988Subtractor;
}

// -----------------------------------------------------------------------------
//  RCWL-9620: the ranging module in M5Stack's Ultrasonic unit
// -----------------------------------------------------------------------------

/// M5's own ceiling, and the part's range.
constexpr float kSonicMaxMm = 4500.0f;

/// Converts the part's 24-bit count of micrometres to millimetres, clamped at
/// kSonicMaxMm. The count is three orders of magnitude finer than an
/// ultrasonic time-of-flight measurement can justify. A factor of 1000 either
/// way still looks like a distance, so the tests pin the scale.
constexpr float sonicMillimetres(uint32_t micrometres) {
    const float mm = static_cast<float>(micrometres) / 1000.0f;
    return mm > kSonicMaxMm ? kSonicMaxMm : mm;
}

/// False for a zero count and for a count beyond the ceiling, which means no
/// echo came back. The driver reports that as no reading.
constexpr bool sonicInRange(uint32_t micrometres) {
    return micrometres > 0 &&
           static_cast<float>(micrometres) / 1000.0f <= kSonicMaxMm;
}

/// Height above the level where the air would be at `seaLevelPa`, by the
/// international barometric formula. Weather moves sea-level pressure by a few
/// hPa a day, which is tens of metres. The result is therefore good for a
/// change in height, such as a flight of stairs, and poor as an absolute
/// altitude. Returns 0 for a pressure of zero or less.
float qmp6988AltitudeM(float pressurePa, float tempC,
                       float seaLevelPa = 101325.0f);

}  // namespace sd::mathx
