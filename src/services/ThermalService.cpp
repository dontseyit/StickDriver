#include "services/ThermalService.h"

#include "core/Log.h"
#include "services/Settings.h"

#include <M5Unified.h>

#include <esp_system.h>

namespace sd {
namespace {

constexpr const char* kNs         = "thermal";
// Leave the old "plateau" key unused. Its values were clamped to a 25 C
// ceiling, and learnPlateau's blend would take eight cold starts to recover
// from one.
constexpr const char* kKeyPlateau = "warmup";

// The device learns the plateau by itself, so it is stored here. Calibration
// holds only values a person measures.

/// The bottom of the BMI270's specified range. Readings at or below it are
/// invalid; exactly -41.0 is the converted invalid-reading sentinel.
constexpr float kImuFloorC = -40.0f;

/// Write the plateau back only after it moves by kSaveDelta, and at most once
/// per kSaveMinGapMs. NVS is flash, and this ticks every second.
constexpr float    kSaveDelta    = 0.05f;
constexpr uint32_t kSaveMinGapMs = 60000;

}  // namespace

// -----------------------------------------------------------------------------
void ThermalService::begin() {
    // Reuse the internal I2C bus that M5Unified started for the IMU and the
    // battery gauge. A second driver on that bus breaks both.
    _pmicOk = (_pm1.begin(&m5::In_I2C) == M5PM1_OK);
    if (!_pmicOk) SD_LOGW("thermal", "PMIC did not answer");

    installSoc();

    load();
    // Pass the reset reason now. Later the model has only temperatures to go
    // on, and a warm restart must not look like a cold start.
    _model.beginSession(startMayBeCold());
    _ready      = true;
    _lastReadMs = 0;
    _lastSaveMs = millis();
}

bool ThermalService::installSoc() {
    // Arduino's temperatureRead() owns a process-wide singleton that cannot
    // be configured or reset, and only one sensor can exist. Read temperatures
    // through ThermalService and leave temperatureRead() uncalled.
    temperature_sensor_config_t cfg =
        TEMPERATURE_SENSOR_CONFIG_DEFAULT(kSocRangeMinC, kSocRangeMaxC);
    if (temperature_sensor_install(&cfg, &_tsens) != ESP_OK) {
        _tsens = nullptr;
        SD_LOGW("thermal", "SoC sensor would not install");
        return false;
    }
    if (temperature_sensor_enable(_tsens) != ESP_OK) {
        temperature_sensor_uninstall(_tsens);
        _tsens = nullptr;
        SD_LOGW("thermal", "SoC sensor would not enable");
        return false;
    }
    return true;
}

void ThermalService::releaseSoc() {
    if (!_tsens) return;
    temperature_sensor_disable(_tsens);
    temperature_sensor_uninstall(_tsens);
    _tsens = nullptr;
}

void ThermalService::read(ThermalReading& out) {
    out = ThermalReading{};

    // Read the SoC sensor only when due. The driver logs an error on every
    // failed call, so a failing sensor waits kSocCooldownMs between attempts.
    const bool due = (_socNextMs == 0) ||
                     static_cast<int32_t>(millis() - _socNextMs) >= 0;
    if (_tsens && due) {
        float socC = 0.0f;
        if (temperature_sensor_get_celsius(_tsens, &socC) == ESP_OK) {
            out.set(TempSource::Soc, socC);
            _socFails  = 0;
            _socNextMs = 0;
        } else {
            if (_socFails < 0xFFFF) ++_socFails;
            // Reinstall on every tenth failure. With the cooldown, that is one
            // attempt every five minutes.
            if (_socFails % kSocRetryAfter == 0) {
                releaseSoc();
                if (installSoc()) ++_socRestarts;
                SD_LOGW("thermal", "SoC sensor restarted (%u)",
                        static_cast<unsigned>(_socRestarts));
            }
            if (_socFails >= kSocRetryAfter) _socNextMs = millis() + kSocCooldownMs;
        }
    }

    // The BMI270 returns 0x8000 when it has no valid temperature, for example
    // outside an active mode. M5Unified converts it like any reading
    // (23 + adc/512) to exactly -41.0 C. That passes set()'s sanity check, so
    // drop anything at or below kImuFloorC.
    float imuC = 0.0f;
    if (M5.Imu.getTemp(&imuC) && imuC > kImuFloorC) out.set(TempSource::Imu, imuC);

    // Keep this out of the model. The value is in millivolts; see the file
    // header.
    _pmicRead = false;
    if (_pmicOk) {
        uint16_t mv = 0;
        if (_pm1.readTemperature(&mv) == M5PM1_OK) {
            _pmicMv   = mv;
            _pmicRead = true;
        }
    }
}

void ThermalService::tick(uint32_t nowMs) {
    if (!_ready) return;
    if (_lastReadMs != 0 && (nowMs - _lastReadMs) < kReadEverySec * 1000u) return;

    const float dt = (_lastReadMs == 0)
                         ? 0.0f
                         : static_cast<float>(nowMs - _lastReadMs) * 0.001f;
    _lastReadMs = nowMs;
    _upSec      = nowMs / 1000u;

    read(_last);
    _model.update(_last, dt, _upSec);
    guardOverheat();

    if (_model.plateauC() > _savedPlateau + kSaveDelta ||
        _model.plateauC() < _savedPlateau - kSaveDelta) {
        _dirty = true;
    }
    if (_dirty && !_holdSaves && (nowMs - _lastSaveMs) >= kSaveMinGapMs) save();
}

void ThermalService::guardOverheat() {
    if (!overheatTrip(_last.hottest(), _last.valid() > 0, kOverheatC, _hotStreak)) {
        return;
    }
    // Log first. After the next two lines the serial port is gone.
    SD_LOGE("thermal", "%.1f C over the %.0f C limit - cutting power",
            static_cast<double>(_last.hottest()),
            static_cast<double>(kOverheatC));
    save();
    // Drops the board to L0 at the PMIC, and deep-sleeps if that fails. Either
    // way it does not come back here.
    M5.Power.powerOff();
}

bool ThermalService::pmicMillivolts(uint16_t& out) const {
    if (!_pmicRead) return false;
    out = _pmicMv;
    return true;
}

bool ThermalService::startMayBeCold() {
    switch (esp_reset_reason()) {
        case ESP_RST_SW:
        case ESP_RST_PANIC:
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:
        case ESP_RST_USB:
        case ESP_RST_JTAG:
        case ESP_RST_CPU_LOCKUP:
            // The board was running a moment ago. A reflash also lands here.
            return false;
        default:
            return true;
    }
}

void ThermalService::forget() {
    _model.reset();
    _socRestarts = 0;
    _model.beginSession(startMayBeCold());
    save();
    SD_LOGI("thermal", "self-heating forgotten");
}

// -----------------------------------------------------------------------------
void ThermalService::load() {
    Settings st(kNs, true);
    if (!st.ok()) {
        _savedPlateau = _model.plateauC();
        return;
    }

    const float p = st.getFloat(kKeyPlateau, -1.0f);
    if (p >= 0.0f) _model.setPlateau(p, true);
    // Copy the value back from the model, because setPlateau clamps. A saved
    // copy that differs from the model marks every tick as a change.
    _savedPlateau = _model.plateauC();
}

void ThermalService::save() {
    Settings st(kNs, false);
    if (!st.ok()) return;
    // Write only a learned plateau. A stored default would look learned on
    // the next boot.
    if (_model.plateauLearned()) st.putFloat(kKeyPlateau, _model.plateauC());
    _savedPlateau = _model.plateauC();
    _lastSaveMs = millis();
    _dirty      = false;
}

}  // namespace sd
