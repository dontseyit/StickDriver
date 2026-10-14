#pragma once
// -----------------------------------------------------------------------------
//  Filtering helpers for slow, high-precision sensor readouts.
//  Hardware-free: unit-testable on the host.
// -----------------------------------------------------------------------------
#include "mathx/Vec3.h"

#include <cstddef>
#include <cstdint>

namespace sd {

// -----------------------------------------------------------------------------
//  AdaptiveVec3Filter
//
//  A plain exponential moving average has to choose between a steady reading
//  and a responsive one. This does both, on the right evidence.
//
//  Judging "is this movement real?" from the newest sample fails. Ambient
//  vibration, a desk in a building or a hand or a running machine, is real
//  acceleration with large instantaneous peaks that average to nothing. Sample
//  by sample it looks exactly like movement, so the filter speeds up and
//  tracks the wobble it was meant to reject.
//
//  So deviation is measured against a short pre-average. Zero-mean vibration
//  barely moves it; a genuine reorientation moves it within a few samples.
//
//    sitting on a shaking desk -> pre-average holds still -> heavy smoothing
//    actually being tilted     -> pre-average follows     -> light smoothing
// -----------------------------------------------------------------------------
class AdaptiveVec3Filter {
public:
    /// `deadbandG` is the sensor's own noise amplitude; `knee` is how many
    /// multiples of it count as a real movement. `preAlpha` sets the length of
    /// the vibration-rejecting pre-average: short enough to be invisible on a
    /// real move, long enough to average out a wobble.
    ///
    /// The pre-average does the rejection, so the knee can be narrow. That
    /// beats a wide knee with a short pre-average on settling time and
    /// steadiness at once, because the pre-average separates vibration from
    /// movement by frequency where the knee can only do it by amplitude.
    void configure(float alphaSlow, float alphaFast, float deadbandG,
                   float knee = 2.5f, float preAlpha = 0.12f) {
        _alphaSlow = alphaSlow;
        _alphaFast = alphaFast;
        _deadband  = deadbandG;
        _knee      = knee;
        _preAlpha  = preAlpha;
    }

    void reset() { _primed = false; }

    Vec3 update(const Vec3& sample) {
        if (!_primed) {
            _state  = sample;
            _pre    = sample;
            _primed = true;
            return _state;
        }

        // Stage 1: ride out zero-mean vibration. ~8 samples, so a real move is
        // still through within a tenth of a second.
        _pre += (sample - _pre) * _preAlpha;

        // Stage 2: adapt on the sustained deviation, never the instantaneous one.
        const float dev  = (_pre - _state).norm();
        const float span = _deadband * _knee;
        float       t    = (span > 0.0f) ? (dev / span) : 1.0f;
        if (t > 1.0f) t = 1.0f;

        // Quartic ease-in. A cubic lifts alpha noticeably at a third of full
        // scale, which is exactly where noise and vibration live.
        const float t2 = t * t;
        const float a  = _alphaSlow + (_alphaFast - _alphaSlow) * (t2 * t2);
        _state += (_pre - _state) * a;
        return _state;
    }

    const Vec3& value() const { return _state; }
    bool        primed() const { return _primed; }

    /// Time constant in seconds at rest, given a sample rate. For checking a
    /// preset against the rate it will actually see.
    float restTauSeconds(float sampleHz) const {
        return (sampleHz > 0.0f && _alphaSlow > 0.0f) ? 1.0f / (sampleHz * _alphaSlow)
                                                      : 0.0f;
    }

private:
    Vec3  _state{};
    Vec3  _pre{};
    float _alphaSlow = 0.005f;
    float _alphaFast = 0.22f;
    float _deadband  = 0.004f;  // g
    float _knee      = 2.5f;
    float _preAlpha  = 0.12f;
    bool  _primed    = false;
};

// -----------------------------------------------------------------------------
//  StabilityDetector
//
//  Tracks the peak-to-peak angular spread of the gravity vector over a sliding
//  window. Once the device is put down and has stopped ringing the spread
//  collapses, so the reading can be called trustworthy and quoted to an extra
//  digit, the window mean having averaged the noise down.
// -----------------------------------------------------------------------------
template <size_t N>
class StabilityDetector {
public:
    /// `thresholdDeg` is the peak-to-peak spread below which a reading is
    /// stable. `releaseFactor` is how much worse it must get before that is
    /// withdrawn: without it the flag chatters on the boundary, and since a
    /// stable reading is quoted from the window mean and an unstable one live,
    /// every chatter is a visible jump.
    void configure(float thresholdDeg, float releaseFactor = 1.8f) {
        _threshold = thresholdDeg;
        _release   = thresholdDeg * releaseFactor;
    }

    void reset() {
        _count  = 0;
        _head   = 0;
        _stable = false;
        _spread = 999.0f;
        _mean   = Vec3{0, 0, 1};
    }

    void push(const Vec3& unitGravity) {
        _buf[_head] = unitGravity;
        _head       = (_head + 1) % N;
        if (_count < N) ++_count;
        recompute();
    }

    bool  full() const      { return _count == N; }
    bool  stable() const    { return _stable; }
    float spreadDeg() const { return _spread; }

    /// Mean of the window, re-normalised. Averaging N samples cuts the noise by
    /// sqrt(N), which is where the extra decimal comes from.
    const Vec3& mean() const { return _mean; }

private:
    /// Computed once per sample, not per query: callers ask several times a
    /// frame and this is an O(N) trigonometric loop.
    void recompute() {
        if (_count == 0) return;

        Vec3 acc{};
        for (size_t i = 0; i < _count; ++i) acc += _buf[i];
        _mean = (acc / static_cast<float>(_count)).normalized();

        float worst = 0.0f;
        for (size_t i = 0; i < _count; ++i) {
            const float a = toDeg(angleBetween(_mean, _buf[i]));
            if (a > worst) worst = a;
        }
        _spread = worst * 2.0f;  // half-spread -> peak-to-peak

        if (!full()) {
            _stable = false;
        } else if (_stable) {
            if (_spread > _release) _stable = false;
        } else if (_spread < _threshold) {
            _stable = true;
        }
    }

    Vec3   _buf[N]{};
    Vec3   _mean{0, 0, 1};
    size_t _count     = 0;
    size_t _head      = 0;
    float  _spread    = 999.0f;
    float  _threshold = 0.10f;
    float  _release   = 0.18f;
    bool   _stable    = false;
};

// -----------------------------------------------------------------------------
//  SteadyReadout
//
//  Quantises a value to its displayed resolution and refuses to move to a
//  neighbouring step until the input has genuinely crossed into it. A last
//  digit that flickers reads as a twitchy instrument even when the measurement
//  is sound, and suppressing a change smaller than the shown resolution costs
//  no accuracy.
// -----------------------------------------------------------------------------
class SteadyReadout {
public:
    /// `step` is the displayed resolution; `hysteresis` is the fraction of a
    /// step the input must overshoot before the display follows.
    void configure(float step, float hysteresis = 0.80f) {
        if (step > 0.0f) _step = step;
        _hyst = _step * hysteresis;
    }

    void reset() { _primed = false; }

    float update(float value) {
        if (!_primed) {
            _held   = quantise(value);
            _primed = true;
        } else if (std::fabs(value - _held) > _hyst) {
            _held = quantise(value);
        }
        return _held;
    }

    float value() const { return _held; }

private:
    float quantise(float v) const { return std::round(v / _step) * _step; }

    float _held   = 0.0f;
    float _step   = 0.01f;
    float _hyst   = 0.0065f;
    bool  _primed = false;
};

}  // namespace sd
