#pragma once
// -----------------------------------------------------------------------------
//  ImuService reads the BMI270 accelerometer and gyroscope.
//
//  Apps get Vec3 values in physical units and a monotonic sample counter. Only
//  this service knows the part number.
// -----------------------------------------------------------------------------
#include "mathx/Vec3.h"

#include <cstdint>

namespace sd {

class ImuService {
public:
    bool begin();
    void end();

    bool available() const { return _ok; }

    /// Fetches a sample if the sensor has one ready. Returns true on new data.
    bool poll();

    const Vec3& accel() const { return _accel; }  ///< g
    const Vec3& gyro() const  { return _gyro; }   ///< deg/s

    uint32_t samples() const   { return _samples; }
    uint32_t lastSampleUs() const { return _lastUs; }

    /// Measured update rate in Hz, for checking that filters get the rate
    /// their constants assume.
    float rateHz() const { return _rateHz; }

    /// Sets the accelerometer's output data rate (ODR).
    ///
    /// M5Unified leaves the BMI270 at its power-on 100 Hz and has no setter.
    /// This rewrites only the ODR nibble of ACC_CONF. The filter bits stay
    /// unchanged, because the part's filter follows the ODR and prevents
    /// aliasing.
    ///
    /// Accepts 100, 200, 400, 800 or 1600 and rounds down. The sensor keeps
    /// its rate until a power cycle, so begin(), end() and
    /// AppManager::startApp() reset it to kDefaultHz.
    bool setSampleRate(uint16_t hz);
    static constexpr uint16_t kDefaultHz = 100;
    uint16_t sampleRateHz() const { return _configuredHz; }

    const char* sensorName() const;

private:
    Vec3     _accel{0, 0, 1};
    Vec3     _gyro{};
    uint32_t _samples = 0;
    uint32_t _lastUs  = 0;
    float    _rateHz  = 0.0f;
    uint16_t _configuredHz = kDefaultHz;
    uint8_t  _addr         = 0;   ///< probed by findBmi270(), 0 until found
    bool     _ok      = false;
};

}  // namespace sd
