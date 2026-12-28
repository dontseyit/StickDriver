#include "mathx/ShockDetect.h"

namespace sd {

// -----------------------------------------------------------------------------
void ShockDetector::reset() {
    _inEvent        = false;
    _startMs        = 0;
    _lastEndMs      = 0;
    _peak           = 0.0f;
    _clipped        = false;
    _freeFall       = false;
    _peakAll        = 0.0f;
    _peakAllClipped = false;
    _lastMag        = 1.0f;
    _freeFallAt     = 0;
    _freeFallSeen   = false;
}

bool ShockDetector::update(const Vec3& a, uint32_t nowMs, ShockEvent& out) {
    const float mag  = a.norm();
    const bool  clip = isClipped(a, _c.clipG);
    _lastMag         = mag;

    if (mag > _peakAll) {
        _peakAll        = mag;
        _peakAllClipped = clip;
    }

    // Track free fall on every sample. A fall comes before the impact that
    // ends it and reads near zero, so no event is open to record it in.
    if (mag < _c.freeFallG) {
        _freeFallAt   = nowMs;
        _freeFallSeen = true;
    }

    if (!_inEvent) {
        if (mag < _c.thresholdG) return false;
        // Hold-off. The ring-down after an impact crosses the threshold many
        // times, and each crossing would log as an event.
        if (_lastEndMs != 0 && (nowMs - _lastEndMs) < _c.holdoffMs) return false;

        _inEvent = true;
        _startMs = nowMs;
        _peak    = mag;
        _clipped = clip;
        // An impact shortly after a fall is that fall landing.
        _freeFall = _freeFallSeen && (nowMs - _freeFallAt) <= _c.freeFallWindowMs;
        return false;
    }

    if (mag > _peak) _peak = mag;
    if (clip) _clipped = true;
    if (mag < _c.freeFallG) _freeFall = true;

    const uint32_t dur = nowMs - _startMs;
    if (mag >= _c.thresholdG && dur < _c.maxDurMs) return false;

    out.atMs     = _startMs;
    out.peakG    = _peak;
    out.durMs    = static_cast<uint16_t>(dur > 0xFFFFu ? 0xFFFFu : dur);
    out.clipped  = _clipped;
    out.freeFall = _freeFall;

    _inEvent   = false;
    _lastEndMs = nowMs;
    return true;
}

// -----------------------------------------------------------------------------
void TiltWatch::arm(const Vec3& gravity) {
    _ref        = gravity.normalized();
    _armed      = true;
    _triggered  = false;
    _inBreach   = false;
    _breachedAt = 0;
    _deviation  = 0.0f;
}

void TiltWatch::disarm() {
    _armed     = false;
    _triggered = false;
    _inBreach  = false;
}

bool TiltWatch::update(const Vec3& a, uint32_t nowMs) {
    if (!_armed) return false;

    const float mag = a.norm();
    _deviation      = toDeg(angleBetween(_ref, a.normalized()));

    // A turn and a knock both count. Under acceleration the measured vector
    // is not gravity, so the magnitude test covers that case.
    const bool breach = (_deviation > _c.tiltDeg) ||
                        (std::fabs(mag - 1.0f) > (_c.shockG - 1.0f));

    if (!breach) {
        _inBreach = false;
        return false;
    }
    if (!_inBreach) {
        _inBreach   = true;
        _breachedAt = nowMs;
        return false;
    }
    if (_triggered) return false;
    if ((nowMs - _breachedAt) < _c.debounceMs) return false;

    _triggered = true;
    return true;
}

}  // namespace sd
