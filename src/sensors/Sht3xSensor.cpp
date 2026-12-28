// -----------------------------------------------------------------------------
//  SHT3x: Sensirion temperature and humidity, one of the two sensors on an
//  ENV III unit.
//
//  The driver departs from M5Stack's SHT3X driver in two places. That driver
//  is written for a sketch that does nothing else.
//
//  * M5Stack's driver commands with 0x2C06, which enables clock stretching.
//    The part then holds SCL low until the measurement finishes, and that
//    would stall this device's frame loop. Sensirion's reference driver offers
//    0x2400, the same high-repeatability measurement without stretching, and
//    states 15 ms. This driver sends 0x2400, returns, and reads on a later
//    tick.
//
//  * M5Stack's driver does not check the CRC. Every Sensirion transfer carries
//    one, and the user plugs and unplugs modules on this bus. An unchecked
//    corrupted read would show as a plausible temperature. A failed CRC leaves
//    the reading invalid, and the screen says so.
//
//  The part has no identity register, so the driver claims it by address and
//  the app says "by address". A passing CRC is the evidence that a Sensirion
//  part answered.
//
//  Every Sensirion command is a two-byte write, so no read-only request can
//  identify the part. The driver therefore sends 0x24 0x00 to whatever sits on
//  its address, as every SHT3x library does. The CRC check stops a wrong guess
//  from becoming a wrong reading.
// -----------------------------------------------------------------------------
#include "sensors/Sensor.h"

#include "mathx/SensorMath.h"
#include "services/PortService.h"

namespace sd::sensors {
namespace {

constexpr SensorInfo kInfo{
    .name  = "SHT3x",
    .what  = "temperature, humidity",
    .addr  = {0x44, 0x45},
    .hasId = false,
};

/// High repeatability, clock stretching disabled.
constexpr uint8_t  kMeasure[2]  = {0x24, 0x00};
/// Sensirion's SHT3X_MEASUREMENT_DURATION_USEC, with a margin.
constexpr uint32_t kConvertMs   = 20;
constexpr uint32_t kIntervalMs  = 500;

class Sht3xSensor : public SensorDriver {
public:
    bool begin(PortService& port, uint8_t addr) override {
        _addr = addr;
        return port.command(_addr, kMeasure, sizeof(kMeasure));
    }

    void poll(PortService& port, uint32_t nowMs) override {
        if (_waiting) {
            if (nowMs - _sentAt < kConvertMs) return;
            _waiting = false;
            _readAt  = nowMs;
            fetch(port);
            return;
        }
        if (nowMs - _readAt < kIntervalMs) return;
        if (port.command(_addr, kMeasure, sizeof(kMeasure))) {
            _sentAt  = nowMs;
            _waiting = true;
        } else {
            _valid  = false;
            _readAt = nowMs;
        }
    }

    int readings(Reading* out, int max) const override {
        int n = 0;
        if (n < max) out[n++] = Reading{"Temperature", _tempC, "C", 1};
        if (n < max) out[n++] = Reading{"Humidity", _rh, "%", 0};
        return n;
    }

    bool valid() const override { return _valid; }

private:
    void fetch(PortService& port) {
        uint8_t b[6]{};
        if (!port.readRaw(_addr, b, sizeof(b))) { _valid = false; return; }

        // Two words, each with its own checksum. A failure in either
        // invalidates the whole sample.
        if (mathx::sht3xCrc(&b[0], 2) != b[2] ||
            mathx::sht3xCrc(&b[3], 2) != b[5]) {
            _valid = false;
            return;
        }

        const uint16_t rawT = static_cast<uint16_t>((b[0] << 8) | b[1]);
        const uint16_t rawH = static_cast<uint16_t>((b[3] << 8) | b[4]);
        _tempC = mathx::sht3xTemperatureC(rawT);
        _rh    = mathx::sht3xHumidity(rawH);
        _valid = true;
    }

    float    _tempC   = 0.0f;
    float    _rh      = 0.0f;
    bool     _valid   = false;
    bool     _waiting = false;
    uint32_t _sentAt  = 0;
    uint32_t _readAt  = 0;
};

}  // namespace

SD_REGISTER_SENSOR(Sht3xSensor, kInfo)

}  // namespace sd::sensors
