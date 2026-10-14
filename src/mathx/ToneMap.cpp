#include "mathx/ToneMap.h"

#include <cmath>

namespace sd {

namespace {
constexpr float kMinBeepMs = 14.0f;   // below this a beep reads as a click
constexpr float kMaxBeepMs = 180.0f;  // above it, it stops reading as a pulse
}

// -----------------------------------------------------------------------------
float ToneMap::progress(float absDeg) const {
    const float range = (_c.rangeDeg > 0.0f) ? _c.rangeDeg : 1.0f;
    const float tol   = (_c.toleranceDeg > 0.0f && _c.toleranceDeg < range)
                            ? _c.toleranceDeg
                            : range * 0.01f;

    if (absDeg <= tol) return 1.0f;
    if (absDeg >= range) return 0.0f;

    // Equal ratios of error give equal steps, so the last tenth of a degree is
    // as audible as the first whole one.
    const float span = std::log2(range / tol);
    return std::log2(range / absDeg) / span;
}

ToneCue ToneMap::map(float signedDeg, bool directional) {
    const float err = std::fabs(signedDeg);
    const float p   = progress(err);

    // Acquire at the tolerance, release at 1.6x it. Without that gap a reading
    // on the boundary flips between pulsed and continuous every tick.
    if (_onTarget) {
        if (err > _c.toleranceDeg * 1.6f) _onTarget = false;
    } else if (err <= _c.toleranceDeg) {
        _onTarget = true;
    }

    ToneCue cue;
    cue.progress = p;
    // Geometric interpolation in both pitch and rate: the ear hears ratios, so
    // a geometric sweep is the one that sounds evenly paced.
    cue.frequency = _c.fMin * std::pow(_c.fMax / _c.fMin, p);

    if (_onTarget) {
        // On target. One unbroken tone at the top of the range, and it stays
        // put while you tighten the bolt.
        cue.continuous = true;
        cue.onTarget   = true;
        cue.frequency  = _c.fMax;
        cue.pulses     = 1;
        return cue;
    }

    const float period = static_cast<float>(_c.slowPeriodMs) *
                         std::pow(static_cast<float>(_c.fastPeriodMs) /
                                      static_cast<float>(_c.slowPeriodMs),
                                  p);
    cue.periodMs = static_cast<uint16_t>(period);
    cue.pulses   = (directional && signedDeg < 0.0f) ? 2 : 1;

    if (cue.pulses == 2) {
        // Two short beeps have to fit inside the same period as one long one,
        // so the rhythm reads as "the same rate, different direction".
        float on  = period * 0.20f;
        float gap = period * 0.16f;
        if (on < kMinBeepMs) on = kMinBeepMs;
        if (gap < kMinBeepMs * 0.6f) gap = kMinBeepMs * 0.6f;
        // Never let the pair overrun its period.
        const float budget = period * 0.85f;
        if (on * 2.0f + gap > budget) {
            const float scale = budget / (on * 2.0f + gap);
            on *= scale;
            gap *= scale;
        }
        cue.onMs  = static_cast<uint16_t>(on);
        cue.gapMs = static_cast<uint16_t>(gap);
    } else {
        // A short blip with plenty of silence after it reads as calmer, and as
        // more precise, than a long tone filling most of the period.
        float on = period * 0.30f;
        if (on < kMinBeepMs) on = kMinBeepMs;
        if (on > kMaxBeepMs) on = kMaxBeepMs;
        cue.onMs = static_cast<uint16_t>(on);
    }
    return cue;
}

// -----------------------------------------------------------------------------
void ToneScheduler::reset() {
    _periodStart = 0;
    _lastFreq    = 0.0f;
    _slot        = 0;
    _primed      = false;
    _continuous  = false;
    _sounding    = false;
}

ToneScheduler::Action ToneScheduler::update(const ToneCue& cue, uint32_t nowMs) {
    Action a;

    if (cue.silent()) {
        if (_sounding) {
            a.stop      = true;
            _sounding   = false;
            _continuous = false;
            _primed     = false;
        }
        return a;
    }

    if (cue.continuous) {
        // Retrigger only on entry or once the pitch has drifted audibly.
        // Restarting an unbroken tone every frame would click at frame rate.
        const bool drift = std::fabs(cue.frequency - _lastFreq) > _lastFreq * 0.02f;
        if (!_continuous || drift) {
            _continuous = true;
            _sounding   = true;
            _lastFreq    = cue.frequency;
            a.play       = true;
            a.continuous = true;
            a.frequency  = cue.frequency;
            a.durationMs = 0;
        }
        return a;
    }

    // Leaving a continuous tone: cut it before the pulse pattern restarts, so
    // the transition is heard as a break rather than a slur.
    if (_continuous) {
        _continuous = false;
        _sounding   = false;
        _primed     = false;
        a.stop      = true;
        return a;
    }

    const uint16_t period = cue.periodMs ? cue.periodMs : 1;
    if (!_primed || (nowMs - _periodStart) >= period) {
        _periodStart = nowMs;
        _slot        = 0;
        _primed      = true;
    }

    const uint32_t elapsed = nowMs - _periodStart;
    const uint32_t offset  = (_slot == 0)
                                 ? 0u
                                 : static_cast<uint32_t>(cue.onMs) + cue.gapMs;

    if (_slot < cue.pulses && elapsed >= offset) {
        ++_slot;
        _sounding   = true;
        _lastFreq   = cue.frequency;
        a.play      = true;
        a.frequency = cue.frequency;
        a.durationMs = cue.onMs ? cue.onMs : 1;
    }
    return a;
}

}  // namespace sd
