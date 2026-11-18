#pragma once
// -----------------------------------------------------------------------------
//  ThermalService reads the die temperatures and cuts power on overheating.
//
//  The model in mathx/Thermal.h learns from the board warming up after
//  switch-on, usually while the launcher or another app is open. So it ticks
//  from AppManager's loop beside the battery poll, and its screen only shows
//  the result.
//
//  These sensors need no capability, so the service runs all the time:
//
//    SoC    the S3's tsens peripheral, installed here directly. Arduino's
//           temperatureRead() owns a static singleton set to 10-50 C (range
//           -10..80) that cannot be reset, and this board idles near 70 C.
//           Owning the sensor gives the right range, lets this service
//           reinstall it when it stops answering, and counts the restarts.
//    IMU    the BMI270's temperature register. ImuService::end() only resets
//           the sample rate, so the part answers whether or not an app owns
//           it. MoodService relies on the same behaviour to watch motion.
//
//  The service reports no ambient temperature, because no ambient model is
//  accurate on this board; see mathx/Thermal.h. It reports the dies as read
//  and the measured self-heating.
//
//  It also runs the overheat guard. The board has no cooling, so after three
//  readings in a row above kOverheatC the guard saves the model and cuts power
//  at the PMIC. No other code watches temperature.
//
//  The PMIC temperature stays out of the model. M5PM1::readTemperature() is
//  documented as returning tenths of a degree, but its body is
//  `return analogRead(M5PM1_ADC_CH_TEMP, value)`, the raw ADC reading in
//  millivolts. The M5PM1 publishes no transfer function to convert it, so the
//  service shows it as raw millivolts. The PMIC is also the charger and runs
//  hot while charging.
// -----------------------------------------------------------------------------
#include "mathx/Thermal.h"

#include <M5PM1.h>
#include <driver/temperature_sensor.h>

#include <cstdint>

namespace sd {

class ThermalService {
public:
    /// Die temperatures change over minutes. Each read is an I2C transaction
    /// on a shared bus, so once a second is enough.
    static constexpr uint32_t kReadEverySec = 1;

    /// The span the SoC sensor is configured for.
    ///
    /// The board idles near 70 C, and 20-100 selects the range that covers it,
    /// so normal use needs no range switch. The driver auto-ranges outside it,
    /// which covers a cold start.
    static constexpr int kSocRangeMinC = 20;
    static constexpr int kSocRangeMaxC = 100;

    /// Consecutive failures before the sensor is reinstalled.
    ///
    /// The sensor can fail persistently, rejecting a value outside -40..125
    /// while the die is near 70 C. The driver sources give no cause.
    static constexpr uint16_t kSocRetryAfter = 10;
    /// Pause between reads once the sensor keeps failing. The driver logs an
    /// error on every failed call.
    static constexpr uint32_t kSocCooldownMs = 30000;

    void begin();
    void tick(uint32_t nowMs);

    /// The temperature at which the guard cuts power, for display.
    static constexpr float overheatLimitC() { return kOverheatC; }

    const ThermalReading& reading() const { return _last; }
    const ThermalModel&   model() const { return _model; }

    /// The PMIC's raw ADC reading in millivolts. Returns false when the PMIC
    /// did not answer. The value is displayed and kept out of the model; see
    /// the file header.
    ///
    /// A charger's TEMP channel usually reads the pack thermistor. If this
    /// value stays flat while the dies climb, the cell sits far from them.
    bool pmicMillivolts(uint16_t& out) const;

    /// Forgets the measured self-heating and starts learning again.
    void forget();

    /// SoC sensor restart count, and whether it answers now. Show both,
    /// because a reading from one die differs from a reading from two.
    uint32_t socRestarts() const { return _socRestarts; }
    bool     socAlive() const { return _socFails == 0; }

    void save();

    /// A tool that times radio edges holds routine saves, because a flash
    /// write stalls code on both cores. The overheat cut-off still saves.
    void holdSaves(bool on) { _holdSaves = on; }

private:
    void load();
    void read(ThermalReading& out);
    /// Cuts power when the dies have been over kOverheatC for long enough. Does
    /// not return when it fires.
    void guardOverheat();
    bool installSoc();
    void releaseSoc();

    M5PM1                       _pm1;
    temperature_sensor_handle_t _tsens = nullptr;

    ThermalReading _last{};
    ThermalModel   _model;

    /// True when the reset reason allows a cold board. After a panic, a
    /// watchdog reset or a reflash, the board was already running.
    static bool startMayBeCold();

    uint8_t  _hotStreak   = 0;   ///< consecutive over-limit readings

    uint16_t _socFails    = 0;   ///< consecutive, reset by any good read
    uint32_t _socRestarts = 0;
    uint32_t _socNextMs   = 0;   ///< 0 = ask every read

    bool     _pmicOk    = false;
    uint16_t _pmicMv    = 0;
    bool     _pmicRead  = false;
    bool     _ready     = false;
    uint32_t _lastReadMs = 0;
    uint32_t _lastSaveMs = 0;
    uint32_t _upSec      = 0;
    float    _savedPlateau = 0.0f;
    bool     _dirty      = false;
    bool     _holdSaves  = false;
};

}  // namespace sd
