#include "services/Calibration.h"

#include "core/Log.h"
#include "services/Settings.h"

#include <cstdio>

namespace sd {
namespace {

constexpr const char* kNs = "calib";

/// Suffix for the key of each value's "measured" flag. The flag is a separate
/// entry because any sentinel float could also be a real calibration.
constexpr const char* kSetSuffix = "!";

const CalSpec kSpecs[kCalCount] = {
    {
        .key      = "micdb",
        .name     = "microphone",
        .part     = "ES8311",
        .quantity = "dBFS to dB SPL",
        .unit     = "dB",
        // An idle room reads about -60 dBFS on this hardware at unity gain,
        // and a quiet room is about 35 dB SPL. That puts the offset near
        // 95 dB, accurate to about +/-10 dB.
        .nominal  = 95.0f,
        .lo       = 40.0f,
        .hi       = 140.0f,
        // The user sets this by matching a live level to a reference meter,
        // so it has no step.
        .step     = 0.0f,
        .where    = "ANALYSER or ROOMS, level page",
    },
};

}  // namespace

// -----------------------------------------------------------------------------
Calibration& Calibration::instance() {
    static Calibration c;
    return c;
}

const CalSpec& Calibration::spec(CalId id) const {
    const int i = static_cast<int>(id);
    return kSpecs[(i >= 0 && i < kCalCount) ? i : 0];
}

void Calibration::begin() {
    if (_ready) return;
    for (int i = 0; i < kCalCount; ++i) {
        _value[i] = kSpecs[i].nominal;
        _set[i]   = false;
    }
    load();
    migrate();
    _ready = true;
}

float Calibration::value(CalId id) const {
    const int i = static_cast<int>(id);
    if (i < 0 || i >= kCalCount) return 0.0f;
    return _value[i];
}

bool Calibration::measured(CalId id) const {
    const int i = static_cast<int>(id);
    return (i >= 0 && i < kCalCount) && _set[i];
}

int Calibration::measuredCount() const {
    int n = 0;
    for (bool b : _set) {
        if (b) ++n;
    }
    return n;
}

void Calibration::set(CalId id, float v) {
    const int i = static_cast<int>(id);
    if (i < 0 || i >= kCalCount) return;
    const CalSpec& sp = kSpecs[i];
    _value[i] = (v < sp.lo) ? sp.lo : (v > sp.hi) ? sp.hi : v;
    _set[i]   = true;
    save(id);
}

void Calibration::clear(CalId id) {
    const int i = static_cast<int>(id);
    if (i < 0 || i >= kCalCount) return;
    _value[i] = kSpecs[i].nominal;
    _set[i]   = false;
    save(id);
}

void Calibration::nudge(CalId id, int steps) {
    const int i = static_cast<int>(id);
    if (i < 0 || i >= kCalCount) return;
    const CalSpec& sp = kSpecs[i];
    if (!(sp.step > 0.0f)) return;
    set(id, _value[i] + sp.step * static_cast<float>(steps));
}

// -----------------------------------------------------------------------------
void Calibration::load() {
    Settings s(kNs, /*readOnly*/ true);
    if (!s.ok()) return;
    for (int i = 0; i < kCalCount; ++i) {
        char flag[20];
        std::snprintf(flag, sizeof(flag), "%s%s", kSpecs[i].key, kSetSuffix);
        if (!s.getBool(flag, false)) continue;
        _value[i] = s.getFloat(kSpecs[i].key, kSpecs[i].nominal);
        _set[i]   = true;
    }
}

void Calibration::save(CalId id) {
    Settings s(kNs, /*readOnly*/ false);
    if (!s.ok()) return;
    const int      i  = static_cast<int>(id);
    const CalSpec& sp = kSpecs[i];
    char           flag[20];
    std::snprintf(flag, sizeof(flag), "%s%s", sp.key, kSetSuffix);
    s.putFloat(sp.key, _value[i]);
    s.putBool(flag, _set[i]);
}

/// Copies calibrations from the stores that held them before this one.
///
/// The old keys stay in place, so an older build still finds its calibration.
/// This reads an old key only when this store has no measured value, so a
/// newer calibration here always wins.
void Calibration::migrate() {
    if (!_set[static_cast<int>(CalId::MicOffsetDb)]) {
        Settings s("analyser", /*readOnly*/ true);
        if (s.ok() && s.getBool("caldone", false)) {
            const float v = s.getFloat("cal", 0.0f);
            // Copy only a positive offset. The old store holds no usable value
            // otherwise.
            if (v > 0.0f) {
                set(CalId::MicOffsetDb, v);
                SD_LOGI("calib", "took the microphone offset from ANALYSER");
            }
        }
    }
}

// -----------------------------------------------------------------------------
float micSpl(float dbfs) {
    return dbfs + calibration().value(CalId::MicOffsetDb);
}

bool micCalibrated() { return calibration().measured(CalId::MicOffsetDb); }

}  // namespace sd
