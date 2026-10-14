#pragma once
// -----------------------------------------------------------------------------
//  SettledCapture: one averaged measurement from a still device.
//
//  Averaging N samples divides white noise by sqrt(N). A two-second capture at
//  100 Hz reduces a ~1.5 mg noise floor to ~0.1 mg, about 0.006 deg. That
//  supports readings to a tenth of a degree.
//
//  The capture aborts if the device moves part way through, and the moved
//  reading is discarded.
// -----------------------------------------------------------------------------
#include "mathx/Vec3.h"

#include <cstdint>

namespace sd {

class SettledCapture {
public:
    enum class State : uint8_t { Idle, Running, Complete, Disturbed };

    /// Starts a capture of `wanted` samples. It aborts if a sample deviates
    /// from the running mean by more than `toleranceDeg`.
    void start(uint32_t wanted, float toleranceDeg = 0.35f) {
        _wanted    = wanted ? wanted : 1;
        _tolerance = toleranceDeg;
        _sum       = Vec3{};
        _n         = 0;
        _state     = State::Running;
    }

    void abort() { _state = State::Idle; }

    bool feed(const Vec3& unitSample) {
        if (_state != State::Running) return false;

        if (_n >= 8) {
            const Vec3 mean = (_sum / static_cast<float>(_n)).normalized();
            if (toDeg(angleBetween(mean, unitSample)) > _tolerance) {
                _state = State::Disturbed;
                return false;
            }
        }
        _sum += unitSample;
        if (++_n >= _wanted) {
            _state = State::Complete;
            return true;
        }
        return false;
    }

    State state() const  { return _state; }
    bool  running() const { return _state == State::Running; }

    float progress() const {
        return (_wanted == 0) ? 0.0f
                              : static_cast<float>(_n) / static_cast<float>(_wanted);
    }

    Vec3 result() const {
        return (_n == 0) ? Vec3{0, 0, 1}
                         : (_sum / static_cast<float>(_n)).normalized();
    }

private:
    Vec3     _sum{};
    uint32_t _n         = 0;
    uint32_t _wanted    = 0;
    float    _tolerance = 0.35f;
    State    _state     = State::Idle;
};

}  // namespace sd
