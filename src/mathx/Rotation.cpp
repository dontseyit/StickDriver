#include "mathx/Rotation.h"

#include <cmath>

namespace sd {

// -----------------------------------------------------------------------------
//  Bias
// -----------------------------------------------------------------------------
void GyroCal::reset() {
    _sum   = Vec3{};
    _sumSq = Vec3{};
    _n     = 0;
}

bool GyroCal::add(const Vec3& g) {
    _sum += g;
    _sumSq += Vec3{g.x * g.x, g.y * g.y, g.z * g.z};
    ++_n;
    return ready();
}

GyroCalibration GyroCal::result() const {
    GyroCalibration out;
    if (_n <= 1) return out;

    const float n = static_cast<float>(_n);
    out.bias      = _sum / n;

    // Use the worst axis, so the drift bound holds for any rotation axis.
    float worst = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float mean = out.bias[i];
        const float var  = _sumSq[i] / n - mean * mean;
        const float sd   = (var > 0.0f) ? std::sqrt(var) : 0.0f;
        if (sd > worst) worst = sd;
    }
    out.sigmaDps = worst;
    out.ready    = _n >= kNeeded;
    return out;
}

bool isStationary(const Vec3& gyroDps, float limitDps) {
    return std::fabs(gyroDps.x) < limitDps && std::fabs(gyroDps.y) < limitDps &&
           std::fabs(gyroDps.z) < limitDps;
}

// -----------------------------------------------------------------------------
//  The gauge
// -----------------------------------------------------------------------------
void RotationGauge::setAxis(RotAxis axis) {
    _mode   = axis;
    _locked = -1;
}

void RotationGauge::zero(const Vec3& accelG) {
    _gRef      = accelG.normalized();
    _deg       = 0.0f;
    _rate      = 0.0f;
    _peak      = 0.0f;
    _movingSec = 0.0f;
    _moving    = false;
    if (_mode == RotAxis::Auto) _locked = -1;
}

float RotationGauge::signedRate(const Vec3& accelG, const Vec3& gyroDps) const {
    switch (_mode) {
        case RotAxis::Vertical:
            // A clockwise turn seen from above is positive. Vec3.h alone
            // defines this convention, so the two RF apps and this one share
            // it.
            return yawRateFrom(gyroDps, accelG);
        case RotAxis::X: return gyroDps.x;
        case RotAxis::Y: return gyroDps.y;
        case RotAxis::Z: return gyroDps.z;
        case RotAxis::Auto:
        default:
            return (_locked >= 0) ? gyroDps[_locked] : 0.0f;
    }
}

void RotationGauge::update(const Vec3& accelG, const Vec3& gyroDps, float dt) {
    if (dt <= 0.0f || dt > 0.5f) return;  // a gap this long is a dropped stream

    const Vec3 g = gyroDps - _cal.bias;

    // Auto locks to the axis of the first motion above kMoveDps and keeps it.
    // Re-picking every sample would let a wobble mid-turn switch axes and
    // silently restart the measurement.
    if (_mode == RotAxis::Auto && _locked < 0 && !isStationary(g, kMoveDps)) {
        _locked = g.dominantAxis();
    }

    _rate = signedRate(accelG, g);

    // Below kMoveDps the device is being held still, so the rate is zeroed and
    // nothing is integrated. Integrating the residual bias for minutes would
    // make the reading drift.
    _moving = !isStationary(g, kMoveDps);
    if (!_moving) {
        _rate = 0.0f;
        return;
    }

    _deg += _rate * dt;
    _movingSec += dt;
    if (std::fabs(_deg) > std::fabs(_peak)) _peak = _deg;
}

float RotationGauge::gravityDeg(const Vec3& accelG) const {
    return toDeg(angleBetween(_gRef, accelG.normalized()));
}

bool RotationGauge::gravityCanSee(const Vec3& accelG) const {
    // Gravity tracks a rotation only to the extent the axis is perpendicular to
    // it. A spin about the vertical does not move it, so return false instead
    // of reporting agreement at zero.
    Vec3 axis;
    switch (_mode) {
        case RotAxis::Vertical: return false;
        case RotAxis::X: axis = Vec3{1, 0, 0}; break;
        case RotAxis::Y: axis = Vec3{0, 1, 0}; break;
        case RotAxis::Z: axis = Vec3{0, 0, 1}; break;
        default:
            if (_locked < 0) return false;
            axis    = Vec3{};
            axis[_locked] = 1.0f;
            break;
    }
    // cos of the angle between the rotation axis and up. Near 1, the two are
    // parallel and gravity cannot see the rotation.
    const float alignment = std::fabs(axis.dot(accelG.normalized()));
    return alignment < 0.5f;  // axis at least 60 degrees off vertical
}

}  // namespace sd
