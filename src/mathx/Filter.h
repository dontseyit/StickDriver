#pragma once
// -----------------------------------------------------------------------------
//  Filters for slow, high-precision sensor readouts.
//  The code makes no hardware calls and is unit-testable on the host.
// -----------------------------------------------------------------------------
#include "mathx/Vec3.h"

#include <cstddef>
#include <cstdint>

namespace sd {

// -----------------------------------------------------------------------------
//  AdaptiveVec3Filter
//
//  An exponential moving average whose alpha rises with sustained movement.
//  It smooths heavily at rest and follows a real reorientation quickly.
//
//  Deviation is measured from a short pre-average of the input. Ambient
//  vibration from a desk, a hand or a machine has large peaks with zero mean.
//  It barely moves the pre-average, while a real reorientation moves it within
//  a few samples. Measured from the newest sample, vibration looks like
//  movement and the filter tracks it.
//
//    sitting on a shaking desk -> pre-average holds still -> heavy smoothing
//    being tilted              -> pre-average follows     -> light smoothing
// -----------------------------------------------------------------------------
class AdaptiveVec3Filter {
public:
    /// `deadbandG` is the sensor's noise amplitude in g. `knee` is the
    /// deviation, in multiples of it, at which alpha reaches `alphaFast`.
    /// `preAlpha` sets the pre-average length. Tune it to average out a wobble
    /// without visibly delaying a real move.
    ///
    /// The pre-average separates vibration from movement by frequency, so keep
    /// the knee narrow. A wide knee with a short pre-average settles slower and
    /// holds less steady.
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

        // The pre-average absorbs zero-mean vibration. At the default preAlpha
        // it spans ~8 samples, and a real move passes within a tenth of a
        // second.
        _pre += (sample - _pre) * _preAlpha;

        // Alpha follows the pre-average's deviation, so only sustained movement
        // speeds the filter up.
        const float dev  = (_pre - _state).norm();
        const float span = _deadband * _knee;
        float       t    = (span > 0.0f) ? (dev / span) : 1.0f;
        if (t > 1.0f) t = 1.0f;

        // The quartic ease-in keeps alpha low at a third of full scale, where
        // noise and vibration sit. A cubic lifts alpha noticeably there.
        const float t2 = t * t;
        const float a  = _alphaSlow + (_alphaFast - _alphaSlow) * (t2 * t2);
        _state += (_pre - _state) * a;
        return _state;
    }

    const Vec3& value() const { return _state; }
    bool        primed() const { return _primed; }

    /// Returns the time constant at rest, in seconds, for a sample rate. Use it
    /// to check a preset against the rate it will run at.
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
//  window. When the device is put down and stops vibrating, the spread drops
//  below the threshold and the reading becomes stable. A stable reading is
//  quoted from the window mean to one extra digit.
// -----------------------------------------------------------------------------
template <size_t N>
class StabilityDetector {
public:
    /// `thresholdDeg` is the peak-to-peak spread below which a reading becomes
    /// stable. Stability ends when the spread exceeds `thresholdDeg` times
    /// `releaseFactor`. Keep the factor above 1, or the flag toggles on the
    /// boundary and the display jumps between the window mean and the live
    /// value.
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

    /// Returns the window mean, re-normalised. Averaging N samples cuts the
    /// noise by sqrt(N) and gives the extra decimal.
    const Vec3& mean() const { return _mean; }

private:
    /// Runs once per pushed sample. It is an O(N) trigonometric loop, and
    /// callers query the results several times a frame.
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
//  Quantises a value to its displayed resolution. The shown value changes only
//  when the input moves further from it than the hysteresis. This stops the
//  last digit from flickering and costs no accuracy, because the suppressed
//  changes are smaller than the shown resolution.
// -----------------------------------------------------------------------------
class SteadyReadout {
public:
    /// `step` is the displayed resolution. `hysteresis` is the fraction of a
    /// step the input must move from the shown value before the display
    /// follows.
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
