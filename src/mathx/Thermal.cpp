#include "mathx/Thermal.h"

#include <cmath>

namespace sd {

namespace {

float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : (v > hi) ? hi : v;
}

/// Time constant of the smoothed die temperature the plateau test reads. It is
/// long enough that one noisy sample cannot end the climb, and short enough to
/// keep up with the climb.
constexpr float kSlowTauSec = 30.0f;

}  // namespace

// -----------------------------------------------------------------------------
const char* tempSourceName(TempSource s) {
    switch (s) {
        case TempSource::Soc:  return "SoC";
        case TempSource::Imu:  return "IMU";
        case TempSource::Pmic: return "PMIC";
        default:               return "?";
    }
}

const char* tempSourcePart(TempSource s) {
    switch (s) {
        case TempSource::Soc:  return "ESP32-S3";
        case TempSource::Imu:  return "BMI270";
        case TempSource::Pmic: return "M5PM1";
        default:               return "?";
    }
}

// -----------------------------------------------------------------------------
void ThermalReading::set(TempSource s, float celsius) {
    const int i = static_cast<int>(s);
    if (i < 0 || i >= kTempSourceCount) return;
    // Treat NaN or an out-of-range value as no report. A NaN would silently
    // corrupt every comparison below.
    if (!(celsius > -100.0f && celsius < 200.0f)) return;
    c[i]  = celsius;
    ok[i] = true;
}

int ThermalReading::valid() const {
    int n = 0;
    for (bool v : ok) {
        if (v) ++n;
    }
    return n;
}

float ThermalReading::coolest() const {
    float best  = 0.0f;
    bool  found = false;
    for (int i = 0; i < kTempSourceCount; ++i) {
        if (!ok[i]) continue;
        if (!found || c[i] < best) { best = c[i]; found = true; }
    }
    return best;
}

float ThermalReading::hottest() const {
    float best  = 0.0f;
    bool  found = false;
    for (int i = 0; i < kTempSourceCount; ++i) {
        if (!ok[i]) continue;
        if (!found || c[i] > best) { best = c[i]; found = true; }
    }
    return best;
}

float ThermalReading::mean() const {
    float sum = 0.0f;
    int   n   = 0;
    for (int i = 0; i < kTempSourceCount; ++i) {
        if (!ok[i]) continue;
        sum += c[i];
        ++n;
    }
    return n ? (sum / static_cast<float>(n)) : 0.0f;
}

float ThermalReading::spread() const {
    if (valid() < 2) return 0.0f;
    return hottest() - coolest();
}

// -----------------------------------------------------------------------------
void ThermalModel::reset() {
    _die         = 0.0f;
    _rise        = 0.0f;
    _plateau     = kDefaultPlateauC;
    _learned     = false;
    _have        = false;
    _anchored    = false;
    _anchorC     = 0.0f;
    _started     = false;
    _maxClimb    = 0.0f;
    _slowDie     = 0.0f;
    _ratePerMin  = 0.0f;
    _plateauDone = false;
    _mayBeCold   = true;
}

void ThermalModel::beginSession(bool mayBeCold) {
    _mayBeCold   = mayBeCold;
    _maxClimb    = 0.0f;
    _anchored    = false;
    _started     = false;
    _plateauDone = false;
    _ratePerMin  = 0.0f;
}

void ThermalModel::setPlateau(float c, bool learned) {
    _plateau = clampf(c, 0.0f, kMaxPlateauC);
    _learned = learned;
}

float ThermalModel::riseC() const {
    // On a possibly-cold session, cap the modelled rise at the observed climb.
    // The lag in update() predicts a climb toward the plateau. A board switched
    // on cold and left idle with the screen dim gets nowhere near it, and an
    // uncapped rise would overstate its self-heating.
    //
    // Cap at the running MAXIMUM climb. Carrying a warm board into a cold room
    // lowers the dies but leaves the self-heating in them.
    if (!_mayBeCold) return _rise;
    return (_rise < _maxClimb) ? _rise : _maxClimb;
}

void ThermalModel::update(const ThermalReading& r, float dt, uint32_t atSec) {
    if (r.valid() < 1) return;

    _die = r.mean();

    if (!_started) {
        _started     = true;
        _anchorC     = _die;
        _slowDie     = _die;
        _sinceAnchor = 0.0f;
        // A session that may have started cold begins with zero rise. Any other
        // session begins at the plateau.
        _rise = _mayBeCold ? 0.0f : _plateau;
        _have = true;
        return;
    }
    if (!(dt > 0.0f)) return;
    _sinceAnchor += dt;

    // -- the rise ------------------------------------------------------------
    // The rise follows a first-order lag toward the plateau. It is small thirty
    // seconds after a cold start and close to the plateau an hour later.
    _rise += (_plateau - _rise) * (1.0f - std::exp(-dt / kWarmupTauSec));

    // -- cold-start detection ------------------------------------------------
    const float climb = _die - _anchorC;
    if (climb > _maxClimb) _maxClimb = climb;

    if (_mayBeCold && !_anchored) {
        if (_maxClimb >= kColdRiseC) {
            _anchored = true;
        } else if (_sinceAnchor >= static_cast<float>(kColdVerdictSec)) {
            // A cold board would have climbed by now. This one did not, so it
            // started warm. Drop the anchor and use the plateau.
            _mayBeCold = false;
            _rise      = _plateau;
        }
    }

    // -- measuring the plateau -----------------------------------------------
    const float prevSlow = _slowDie;
    _slowDie += (_die - _slowDie) * (1.0f - std::exp(-dt / kSlowTauSec));
    const float rate = (_slowDie - prevSlow) * (60.0f / dt);
    // Smooth the rate too. A difference of two smoothed values is still noisy
    // enough to end the climb early.
    _ratePerMin += (rate - _ratePerMin) * 0.1f;

    if (_anchored && !_plateauDone && _sinceAnchor >= static_cast<float>(kPlateauMinSec) &&
        _ratePerMin < kPlateauRateCPerMin) {
        learnPlateau(atSec);
    }
}

void ThermalModel::learnPlateau(uint32_t) {
    const float observed = clampf(_maxClimb, 0.0f, kMaxPlateauC);
    // The climb has stopped and the session started at room temperature, so
    // the whole climb is self-heating.
    _plateau     = _learned ? (_plateau + (observed - _plateau) * kPlateauBlend)
                            : observed;
    _learned     = true;
    _plateauDone = true;
    // The rise now equals the observed climb, so set it directly.
    _rise = observed;
}

bool overheatTrip(float hottestC, bool valid, float limitC, uint8_t& streak) {
    if (!valid) return false;
    if (hottestC < limitC) {
        streak = 0;
        return false;
    }
    if (streak < 0xFF) ++streak;
    return streak >= kOverheatSamples;
}

}  // namespace sd
