#include "mathx/Inclinometer.h"

namespace sd {

// -----------------------------------------------------------------------------
float axisElevationDeg(const Vec3& unitGravity, int axis) {
    const int   a = (axis + 1) % 3;
    const int   b = (axis + 2) % 3;
    const float perp =
        std::sqrt(unitGravity[a] * unitGravity[a] + unitGravity[b] * unitGravity[b]);
    // atan2 rather than asin: identical for unit input, but it keeps its
    // precision as the axis approaches vertical, where asin goes soft.
    return toDeg(std::atan2(unitGravity[axis], perp));
}

// -----------------------------------------------------------------------------
//  AxisCal
// -----------------------------------------------------------------------------
void AxisCal::applyFlipPair(int axis, const Vec3& up, const Vec3& down) {
    if (axis < 0 || axis > 2) return;
    const float b = (up[axis] + down[axis]) * 0.5f;
    const float g = (up[axis] - down[axis]) * 0.5f;

    // A sane gain sits within a few percent of 1. Anything else means the two
    // captures were not 180 deg apart, so refuse rather than poison the
    // calibration.
    if (g < 0.7f || g > 1.3f) return;

    bias[axis] = b;
    gain[axis] = g;
    axesDone |= static_cast<uint8_t>(1u << axis);
}

// -----------------------------------------------------------------------------
//  Face
// -----------------------------------------------------------------------------
Face Face::fromGravity(const Vec3& g) {
    Face f;
    f.axis = g.dominantAxis();
    f.sign = (g[f.axis] >= 0.0f) ? 1.0f : -1.0f;
    return f;
}

const char* Face::name() const {
    // Named by body axis rather than by a guess at the enclosure's geometry.
    // Z is the display normal; X and Y lie in the screen plane.
    switch (axis) {
        case 0: return (sign > 0) ? "EDGE X+" : "EDGE X-";
        case 1: return (sign > 0) ? "EDGE Y+" : "EDGE Y-";
        default: return (sign > 0) ? "FLAT" : "FLAT INV";
    }
}

// -----------------------------------------------------------------------------
//  Inclinometer
// -----------------------------------------------------------------------------
LevelReading Inclinometer::solve(const Vec3& rawAccel) {
    Vec3        g = _cal.apply(rawAccel);
    const float n = g.norm();
    // Reject anything that is not plausibly a device at rest in 1 g.
    if (n < 0.25f || n > 2.5f) return LevelReading{};
    return solveUnit(g / n);
}

LevelReading Inclinometer::solveUnit(const Vec3& g) {
    LevelReading r;

    if (_autoFace) {
        const Face cand = Face::fromGravity(g);
        // Hysteresis: commit to a new face only once it is within ~37 deg of
        // vertical, so a device balanced near a corner does not oscillate.
        if (cand != _face && std::fabs(g[cand.axis]) >= 0.80f) _face = cand;
    }
    r.face = _face;

    // A reference taken on one face cannot be honoured on another.
    if (_hasRef && _refFace != _face) _hasRef = false;

    // ZERO reference, as a true rotation so it stays correct at any attitude.
    const Vec3 up = _face.up();
    const Vec3 gc = _hasRef ? rotateFromTo(g, _gRef, up) : g;

    int a, b;
    _face.planeAxes(a, b);

    // Instrument error subtracted in the angle domain. It is always a fraction
    // of a degree, so this is exact well below the noise floor.
    r.tiltA   = axisElevationDeg(gc, a) - _zeroDeg[a];
    r.tiltB   = axisElevationDeg(gc, b) - _zeroDeg[b];
    r.total   = toDeg(angleBetween(gc, up));
    r.heading = toDeg(std::atan2(r.tiltB, r.tiltA));
    r.gravity = gc;
    r.valid   = true;
    return r;
}

// -----------------------------------------------------------------------------
//  ReversalCalibration
// -----------------------------------------------------------------------------
bool ReversalCalibration::capture(const Vec3& g) {
    if (_stage == Stage::NeedFirst) {
        _first = g.normalized();
        _stage = Stage::NeedSecond;
        return false;
    }
    if (_stage != Stage::NeedSecond) return false;

    const Vec3 second = g.normalized();

    int a, b;
    _face.planeAxes(a, b);

    const float r1a = axisElevationDeg(_first, a);
    const float r1b = axisElevationDeg(_first, b);
    const float r2a = axisElevationDeg(second, a);
    const float r2b = axisElevationDeg(second, b);

    // Turning the device 180 deg about the vertical reverses the sense of any
    // real slope but leaves the instrument's own error where it was.
    _errDeg    = {0, 0, 0};
    _errDeg[a] = (r1a + r2a) * 0.5f;
    _errDeg[b] = (r1b + r2b) * 0.5f;

    _surfaceA = (r1a - r2a) * 0.5f;
    _surfaceB = (r1b - r2b) * 0.5f;

    _stage = Stage::Done;
    return true;
}

// -----------------------------------------------------------------------------
//  Protractor
// -----------------------------------------------------------------------------
ProtractorResult Protractor::measure(const Vec3& gravity) const {
    ProtractorResult out;
    if (!_has) return out;

    // The angle between the two gravity vectors is exactly the angle the device
    // turned through, provided the rotation was about a horizontal axis, which
    // covers every bevel, miter and tilt measurement. It needs no knowledge of
    // WHICH axis, so the device can be held any way up.
    out.included   = toDeg(angleBetween(_ref, gravity.normalized()));
    out.complement = 90.0f - out.included;
    out.supplement = 180.0f - out.included;
    out.miter      = out.supplement * 0.5f;
    out.valid      = true;
    return out;
}

}  // namespace sd
