#pragma once
// -----------------------------------------------------------------------------
//  Inclinometer - the maths behind the digital level and protractor.
//
//  Hardware-free by design (no Arduino headers), so every claim it makes about
//  accuracy can be checked on the host with `pio test -e native`.
//
//  A resting accelerometer measures the reaction to gravity, so its output is
//  the WORLD-UP direction in body coordinates: on its back on a level bench,
//  the StickS3 reads g = (0, 0, +1). It follows that gx is dot(X_body, up), so
//  the elevation of the body X axis is exactly asin(gx), with no small-angle
//  assumption. Each axis reads its own true inclination independently, which is
//  what makes a two-axis bubble honest.
//
//  Three corrections, applied in this order:
//
//  1. AxisCal    per-axis bias and gain in the raw sensor domain, from flipping
//                an axis through 180 deg. Removes the BMI270's ~20-50 mg offset
//                and ~1-2% scale error. Persisted.
//
//  2. zeroDeg    the instrument's residual angular error, from the reversal
//                method (read, spin 180 deg about the vertical on the same
//                surface, read again). Also absorbs the die-to-case
//                misalignment no sensor calibration can see. Always small, so
//                it is a per-axis angular subtraction. Persisted.
//
//  3. gRef       an arbitrary reference attitude captured by ZERO, for
//                levelling against an existing surface. May be at any attitude,
//                so it is applied as a true 3D rotation.
// -----------------------------------------------------------------------------
#include "mathx/Vec3.h"

#include <cstdint>

namespace sd {

// -----------------------------------------------------------------------------
//  Per-axis sensor calibration
// -----------------------------------------------------------------------------
struct AxisCal {
    Vec3     bias{0.0f, 0.0f, 0.0f};  ///< additive offset, g
    Vec3     gain{1.0f, 1.0f, 1.0f};  ///< multiplicative scale error
    uint8_t  axesDone = 0;            ///< bit i set once axis i has a flip pair

    Vec3 apply(const Vec3& raw) const { return (raw - bias).divided(gain); }

    bool axisValid(int axis) const { return (axesDone & (1u << axis)) != 0; }
    bool complete() const { return axesDone == 0b111; }

    /// Two-point flip calibration for one axis.
    ///
    ///   up   = reading with +axis at the sky   -> (1+s)*(+1) + b
    ///   down = reading with +axis at the floor -> (1+s)*(-1) + b
    ///
    /// so bias = (up + down) / 2 and gain = (up - down) / 2, cancelling the
    /// offset and the scale error at once.
    void applyFlipPair(int axis, const Vec3& up, const Vec3& down);

    void reset() { bias = {0, 0, 0}; gain = {1, 1, 1}; axesDone = 0; }
};

// -----------------------------------------------------------------------------
//  Which face of the device is currently the reference
// -----------------------------------------------------------------------------
struct Face {
    int   axis = 2;     ///< body axis expected to point up: 0=X, 1=Y, 2=Z
    float sign = 1.0f;  ///< +1 or -1

    Vec3 up() const { Vec3 v{}; v[axis] = sign; return v; }

    /// The two in-plane axes, in a right-handed order for display.
    void planeAxes(int& a, int& b) const {
        a = (axis + 1) % 3;
        b = (axis + 2) % 3;
    }

    bool operator==(const Face& o) const { return axis == o.axis && sign == o.sign; }
    bool operator!=(const Face& o) const { return !(*this == o); }

    static Face fromGravity(const Vec3& g);
    const char* name() const;
};

// -----------------------------------------------------------------------------
//  A single resolved reading
// -----------------------------------------------------------------------------
struct LevelReading {
    Vec3  gravity{0, 0, 1};  ///< calibrated, corrected, unit-length
    Face  face{};
    float tiltA   = 0.0f;    ///< deg, elevation of the first in-plane axis
    float tiltB   = 0.0f;    ///< deg, elevation of the second in-plane axis
    float total   = 0.0f;    ///< deg, total angle away from the reference face
    float heading = 0.0f;    ///< deg, direction of steepest ascent, 0 = +A axis
    bool  valid   = false;
};

// -----------------------------------------------------------------------------
//  Inclinometer
// -----------------------------------------------------------------------------
class Inclinometer {
public:
    // -- calibration state ---------------------------------------------------
    void           setAxisCal(const AxisCal& c) { _cal = c; }
    const AxisCal& axisCal() const              { return _cal; }
    AxisCal&       axisCal()                    { return _cal; }

    /// Residual instrument error, per body axis, in degrees.
    void        setZeroOffsets(const Vec3& deg) { _zeroDeg = deg; }
    const Vec3& zeroOffsets() const             { return _zeroDeg; }

    // -- reference attitude (the ZERO button) --------------------------------
    /// Captures the current attitude as "level". The reference is tied to the
    /// face current when it was taken: stand the device on another face and it
    /// is dropped, since a reference measured on one face says nothing about
    /// another.
    void setReference(const Vec3& gravity) {
        _gRef    = gravity.normalized();
        _refFace = _face;
        _hasRef  = true;
    }
    void clearReference()                  { _hasRef = false; }
    bool hasReference() const              { return _hasRef; }
    const Vec3& reference() const          { return _gRef; }

    // -- face selection ------------------------------------------------------
    /// Auto mode re-picks the reference face from gravity on every solve, with
    /// hysteresis so a device balanced near 45 deg does not flicker.
    void setAutoFace(bool on)     { _autoFace = on; }
    bool autoFace() const         { return _autoFace; }
    void setFace(const Face& f)   { _face = f; _autoFace = false; }
    const Face& face() const      { return _face; }

    /// Raw accelerometer vector in g -> fully corrected reading. Invalid when
    /// the magnitude is not plausibly 1 g, because under acceleration the
    /// vector no longer points at the sky.
    LevelReading solve(const Vec3& rawAccel);

    /// Same, for a caller that has already calibrated, filtered and normalised
    /// the vector, which is what the level app does so it can filter in the
    /// calibrated domain.
    LevelReading solveUnit(const Vec3& unitGravity);

    /// Calibrated gravity only, without face resolution or the ZERO reference.
    /// This is the vector the reversal calibration works on.
    Vec3 calibratedGravity(const Vec3& rawAccel) const {
        return _cal.apply(rawAccel).normalized();
    }

private:
    AxisCal _cal{};
    Vec3    _zeroDeg{0, 0, 0};
    Vec3    _gRef{0, 0, 1};
    Face    _face{};
    Face    _refFace{};
    bool    _hasRef   = false;
    bool    _autoFace = true;
};

// -----------------------------------------------------------------------------
//  Reversal calibration
//
//  Read the device on a surface, spin it 180 deg about the vertical without
//  leaving that surface, read it again. A real slope reverses sign between the
//  two poses; the instrument's own error does not. So:
//
//      instrument error = (r1 + r2) / 2
//      true surface     = (r1 - r2) / 2
//
//  The reference surface need not be level, only flat and still.
// -----------------------------------------------------------------------------
class ReversalCalibration {
public:
    enum class Stage : uint8_t { Idle, NeedFirst, NeedSecond, Done };

    void begin(const Face& face) {
        _face  = face;
        _stage = Stage::NeedFirst;
        _errDeg = {0, 0, 0};
        _surfaceA = _surfaceB = 0.0f;
    }
    void cancel() { _stage = Stage::Idle; }

    Stage stage() const { return _stage; }
    const Face& face() const { return _face; }

    /// Feed a settled gravity vector for the current pose. Returns true when
    /// the second capture completed the calibration.
    bool capture(const Vec3& calibratedGravity);

    /// The instrument error to hand to Inclinometer::setZeroOffsets().
    const Vec3& errorDeg() const { return _errDeg; }

    /// What the reference surface measures, once the instrument error has been
    /// divided out: a free by-product of the procedure.
    float surfaceTiltA() const { return _surfaceA; }
    float surfaceTiltB() const { return _surfaceB; }

private:
    Face   _face{};
    Stage  _stage = Stage::Idle;
    Vec3   _first{};
    Vec3   _errDeg{0, 0, 0};
    float  _surfaceA = 0.0f, _surfaceB = 0.0f;
};

// -----------------------------------------------------------------------------
//  Protractor - included angle between two captured attitudes
// -----------------------------------------------------------------------------
struct ProtractorResult {
    float included   = 0.0f;  ///< deg, 0..180, the angle actually turned through
    float complement = 0.0f;  ///< deg, 90 - included
    float supplement = 0.0f;  ///< deg, 180 - included
    float miter      = 0.0f;  ///< deg, the saw setting for a joint of `included`
    bool  valid      = false;
};

class Protractor {
public:
    void setReference(const Vec3& gravity) { _ref = gravity.normalized(); _has = true; }
    void clear()                           { _has = false; }
    bool hasReference() const              { return _has; }
    const Vec3& reference() const          { return _ref; }

    ProtractorResult measure(const Vec3& gravity) const;

private:
    Vec3 _ref{0, 0, 1};
    bool _has = false;
};

/// Elevation of body axis `axis` above the horizontal plane, in degrees.
/// Exact for any attitude - see the note at the top of this file.
float axisElevationDeg(const Vec3& unitGravity, int axis);

}  // namespace sd
