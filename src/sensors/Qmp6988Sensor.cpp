// -----------------------------------------------------------------------------
//  QMP6988: barometric pressure, one of the two sensors on an ENV III unit.
//
//  The register sequence and configuration values are M5Stack's, from their
//  M5Unit-ENV driver: reset, read the 25-byte calibration block at 0xA0, then
//  normal mode with an 8x pressure oversample, 1x temperature and the 4-tap
//  filter. The compensation polynomial those coefficients feed is in
//  mathx/SensorMath, where it is unit-tested.
//
//  The part has an identity register, 0xD1 reading 0x5C, so unlike the SHT3x
//  it can prove what it is. A TCA9548A multiplexer also uses 0x70, and the
//  register tells the two apart.
//
//  Pressure depends on die temperature, so each poll reads both and
//  compensates them together. The temperature it reports is the die's, a
//  degree or two above ambient once the board has been on a while. The SHT3x
//  on the same unit is the better thermometer.
// -----------------------------------------------------------------------------
#include "sensors/Sensor.h"

#include "mathx/SensorMath.h"
#include "services/PortService.h"

#include <Arduino.h>

namespace sd::sensors {
namespace {

constexpr SensorInfo kInfo{
    .name  = "QMP6988",
    .what  = "barometric pressure",
    .addr  = {0x70, 0x56},
    .hasId = true,
    .idReg = 0xD1,
    .idVal = 0x5C,
};

constexpr uint8_t kRegReset   = 0xE0;
constexpr uint8_t kRegConfig  = 0xF1;  // IIR filter
constexpr uint8_t kRegCtrl    = 0xF4;  // mode and oversampling
constexpr uint8_t kRegData    = 0xF7;  // pressure then temperature, 6 bytes
constexpr uint8_t kRegCalib   = 0xA0;

// Normal mode (0x03), pressure oversampling 8x in bits 2-4, temperature 1x in
// bits 5-7. M5Stack's driver sets the same values.
constexpr uint8_t kCtrlValue   = 0x03 | (0x04 << 2) | (0x01 << 5);
constexpr uint8_t kFilterValue = 0x02;  // 4-tap

constexpr uint32_t kIntervalMs = 500;

class Qmp6988Sensor : public SensorDriver {
public:
    bool begin(PortService& port, uint8_t addr) override {
        _addr = addr;

        // M5Stack's driver resets with a write of 0xE6 followed by 0x00. The
        // part then needs time to reload its trim.
        port.writeReg(_addr, kRegReset, 0xE6);
        delay(20);
        port.writeReg(_addr, kRegReset, 0x00);
        delay(20);

        uint8_t raw[mathx::kQmp6988CalBytes]{};
        for (size_t i = 0; i < sizeof(raw); ++i) {
            if (!port.readReg(_addr, static_cast<uint8_t>(kRegCalib + i), raw[i]))
                return false;
        }
        mathx::qmp6988Calibrate(raw, _cal);

        return port.writeReg(_addr, kRegConfig, kFilterValue) &&
               port.writeReg(_addr, kRegCtrl, kCtrlValue);
    }

    void poll(PortService& port, uint32_t nowMs) override {
        if (_readAt && nowMs - _readAt < kIntervalMs) return;
        _readAt = nowMs;

        // Six bytes, one register per transaction: pressure, then temperature.
        // Pressure compensated against an older temperature sample would lag
        // each time the die warms.
        uint8_t b[6]{};
        for (size_t i = 0; i < sizeof(b); ++i) {
            if (!port.readReg(_addr, static_cast<uint8_t>(kRegData + i), b[i])) {
                _valid = false;
                return;
            }
        }

        const int32_t dp = mathx::qmp6988Raw(b[0], b[1], b[2]);
        const int32_t dt = mathx::qmp6988Raw(b[3], b[4], b[5]);

        const int16_t tx = mathx::qmp6988CompensateT(_cal, dt);
        const int32_t px = mathx::qmp6988CompensateP(_cal, dp, tx);

        _tempC      = tx / 256.0f;
        _pressurePa = px / 16.0f;
        _valid      = _pressurePa > 30000.0f && _pressurePa < 130000.0f;
    }

    int readings(Reading* out, int max) const override {
        int n = 0;
        if (n < max) out[n++] = Reading{"Pressure", _pressurePa / 100.0f, "hPa", 1};
        if (n < max) out[n++] = Reading{"Die temp", _tempC, "C", 1};
        if (n < max) {
            out[n++] = Reading{"Altitude",
                               mathx::qmp6988AltitudeM(_pressurePa, _tempC), "m",
                               0};
        }
        return n;
    }

    bool valid() const override { return _valid; }

private:
    mathx::Qmp6988Cal _cal;
    float             _pressurePa = 0.0f;
    float             _tempC      = 0.0f;
    bool              _valid      = false;
    uint32_t          _readAt     = 0;
};

}  // namespace

SD_REGISTER_SENSOR(Qmp6988Sensor, kInfo)

}  // namespace sd::sensors
