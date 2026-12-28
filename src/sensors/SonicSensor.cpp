// -----------------------------------------------------------------------------
//  SonicSensor: M5Stack's Ultrasonic unit, RCWL-9620 ranging over I2C.
//
//  The protocol is from M5Stack's M5Unit-Sonic library: write 0x01, wait, read
//  three bytes. Those three are a 24-bit big-endian count of micrometres,
//  clamped by M5's driver at 4500 mm, the part's range.
//
//  The count is finer than the measurement. The speed of sound alone moves by
//  0.6 m/s per degree, so a room's temperature swing is worth several
//  millimetres over this range. The scale matters more than the resolution: a
//  factor of a thousand either way still looks like a distance. The conversion
//  is in mathx/SensorMath, with tests on both the scale and the clamp.
//
//  The driver departs from M5's in two places:
//
//  * M5's driver blocks for 120 ms between the trigger and the read. This one
//    commands, returns, and reads on a later tick, as the SHT3x driver does.
//
//  * M5's driver returns 4500 mm when nothing came back. That reads as a
//    measurement at 4.5 metres, and it is the absence of an echo. Out of range
//    shows as no reading here.
//
//  The unit has no identity register, so the driver claims it by address
//  alone. It shares 0x57 with the MAX30102, which has one. SensorRegistry
//  checks every part that can prove itself first, so a pulse oximeter is never
//  mistaken for a rangefinder.
// -----------------------------------------------------------------------------
#include "sensors/Sensor.h"

#include "mathx/SensorMath.h"
#include "services/PortService.h"

namespace sd::sensors {
namespace {

constexpr SensorInfo kInfo{
    .name  = "Ultrasonic",
    .what  = "distance",
    .addr  = {0x57, 0x00},
    .hasId = false,
};

constexpr uint8_t  kTrigger    = 0x01;
/// M5's own wait between command and read.
constexpr uint32_t kConvertMs  = 120;
constexpr uint32_t kIntervalMs = 250;

class SonicSensor : public SensorDriver {
public:
    bool begin(PortService& port, uint8_t addr) override {
        _addr = addr;
        // An acknowledged trigger is the only confirmation a device with no
        // identity register can give. begin() has no timestamp to start the
        // 120 ms from, so the first poll triggers again and times the wait.
        return port.command(_addr, &kTrigger, 1);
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
        if (!trigger(port, nowMs)) {
            _valid  = false;
            _readAt = nowMs;
        }
    }

    int readings(Reading* out, int max) const override {
        if (max < 1) return 0;
        out[0] = Reading{"Distance", _mm, "mm", 0};
        return 1;
    }

    bool valid() const override { return _valid; }

private:
    bool trigger(PortService& port, uint32_t nowMs) {
        if (!port.command(_addr, &kTrigger, 1)) return false;
        _sentAt  = nowMs;
        _waiting = true;
        return true;
    }

    void fetch(PortService& port) {
        uint8_t b[3]{};
        if (!port.readRaw(_addr, b, sizeof(b))) { _valid = false; return; }

        const uint32_t um = (static_cast<uint32_t>(b[0]) << 16) |
                            (static_cast<uint32_t>(b[1]) << 8) | b[2];

        _valid = mathx::sonicInRange(um);
        if (_valid) _mm = mathx::sonicMillimetres(um);
    }

    float    _mm      = 0.0f;
    bool     _valid   = false;
    bool     _waiting = false;
    uint32_t _sentAt  = 0;
    uint32_t _readAt  = 0;
};

}  // namespace

SD_REGISTER_SENSOR(SonicSensor, kInfo)

}  // namespace sd::sensors
