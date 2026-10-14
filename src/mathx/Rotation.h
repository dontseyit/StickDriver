#pragma once
// -----------------------------------------------------------------------------
//  Rotation: angle swept, measured with the gyroscope.
//
//  LEVEL finds gravity in body coordinates, so it cannot see rotation ABOUT
//  gravity. Spin the device flat on a bench and every accelerometer axis reads
//  the same as before. The gyroscope measures angular rate directly, so the
//  angle is its integral and needs no external reference.
//
//  Integrating a rate accumulates its error. A gyro at rest reads a bias of a
//  fraction of a degree per second, and the integrated angle grows without
//  bound. Three rules limit that error:
//
//  1. MEASURE THE BIAS. Hold still, average, subtract. The spread of those
//     samples gives sigma, and sigma sets the drift rate.
//
//  2. STOP INTEGRATING WHEN THE DEVICE IS STILL. A measurement is seconds of
//     motion inside minutes of holding steady, so drift accrues only while the
//     device moves. The reading also holds still on screen.
//
//  3. REPORT THE ERROR. driftBoundDeg() is sigma times the time spent moving.
//
//  When the rotation axis is horizontal, gravity moves through the body frame
//  by exactly the angle the gyro integrated. gravityDeg() computes this
//  independent value, and a disagreement means the gyro answer is wrong. When
//  the axis is vertical, gravity does not move and no check is possible.
//  gravityCanSee() reports that case, because gravityDeg() then reads near
//  zero.
//
//  The code makes no hardware calls and is unit-tested on the host.
// -----------------------------------------------------------------------------
#include "mathx/Vec3.h"

#include <cstdint>

namespace sd {

// -----------------------------------------------------------------------------
//  Bias
// -----------------------------------------------------------------------------
struct GyroCalibration {
    Vec3  bias{};             ///< deg/s to subtract from every reading
    float sigmaDps = 0.0f;    ///< 1 sigma of the residual, worst axis
    bool  ready    = false;
};

/// Averages gyro samples taken while the device is still.
///
/// It also records the spread, which sets the drift rate. A bias measured to
/// within 0.02 deg/s drifts a degree in about a minute of motion; one measured
/// to within 0.5 deg/s drifts a degree in two seconds.
class GyroCal {
public:
    /// About a second of samples at 100 Hz. That averages out the noise and is
    /// short enough for a person to hold still.
    static constexpr int kNeeded = 100;

    void reset();
    /// Adds one sample. Returns true once the estimate is usable.
    bool add(const Vec3& gyroDps);

    int  count() const { return _n; }
    bool ready() const { return _n >= kNeeded; }
    GyroCalibration result() const;

private:
    Vec3 _sum{};
    Vec3 _sumSq{};
    int  _n = 0;
};

/// Returns true when every axis reads below `limitDps`, still enough for a zero
/// reference. The default allows hand tremor, because a hand is never fully
/// still and a tighter limit would never trigger.
bool isStationary(const Vec3& gyroDps, float limitDps = 1.5f);

// -----------------------------------------------------------------------------
//  The gauge
// -----------------------------------------------------------------------------
enum class RotAxis : uint8_t {
    Auto,      ///< lock to whichever body axis the first real motion is about
    Vertical,  ///< about world up, the rotation an accelerometer cannot see
    X,
    Y,
    Z,
};

class RotationGauge {
public:
    /// Below this, motion is treated as noise and not integrated.
    static constexpr float kMoveDps = 1.5f;

    void setCalibration(const GyroCalibration& cal) { _cal = cal; }
    void setAxis(RotAxis axis);
    RotAxis axis() const { return _mode; }

    /// Starts a new measurement from the current attitude.
    void zero(const Vec3& accelG);

    void update(const Vec3& accelG, const Vec3& gyroDps, float dt);

    /// Returns the signed angle swept since zero.
    ///
    /// Keep the name sweptDeg. Arduino.h has `#define degrees(rad)`, so a
    /// method named `degrees` gives a syntax error inside Arduino.h in any app
    /// that includes both. Host tests do not include Arduino.h and miss the
    /// clash.
    float sweptDeg() const { return _deg; }
    float rateDps() const { return _rate; }
    float peakDeg() const { return _peak; }
    float turns() const { return _deg / 360.0f; }
    bool  moving() const { return _moving; }

    /// Seconds spent rotating since zero. driftBoundDeg() multiplies sigma by
    /// this time.
    float movingSec() const { return _movingSec; }
    float driftBoundDeg() const { return _cal.sigmaDps * _movingSec; }

    /// Returns the body axis Auto locked to, or -1 before it locks.
    int lockedAxis() const { return _locked; }

    /// Returns how far gravity has moved through the body frame since zero, in
    /// degrees. This is the independent check on sweptDeg(). It is unsigned and
    /// meaningless past 180.
    float gravityDeg(const Vec3& accelG) const;

    /// Returns false when the rotation is about the vertical. gravityDeg() then
    /// reads near zero however far the device has turned.
    bool gravityCanSee(const Vec3& accelG) const;

private:
    float signedRate(const Vec3& accelG, const Vec3& gyroDps) const;

    GyroCalibration _cal{};
    RotAxis         _mode = RotAxis::Auto;
    int             _locked = -1;

    Vec3  _gRef{0.0f, 0.0f, 1.0f};
    float _deg       = 0.0f;
    float _rate      = 0.0f;
    float _peak      = 0.0f;
    float _movingSec = 0.0f;
    bool  _moving    = false;
};

}  // namespace sd
