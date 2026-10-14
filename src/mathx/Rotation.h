#pragma once
// -----------------------------------------------------------------------------
//  Rotation - angle swept, from the half of the IMU nothing else uses.
//
//  LEVEL measures tilt by finding gravity in body coordinates, which works
//  because gravity is an absolute reference. It also means LEVEL is blind to
//  rotation ABOUT gravity: spin the device flat on a bench and every
//  accelerometer axis reads what it read before. Not less accurately; there is
//  no signal at all. The gyroscope is the only part on this board that can see
//  that rotation, measuring angular rate directly, so the angle is its integral
//  and no external reference is involved.
//
//  Integrating a rate accumulates its error. A gyro at rest reads a bias of a
//  fraction of a degree per second, which integrates into an angle that grows
//  without bound. Three things keep that honest:
//
//  1. BIAS IS MEASURED, not assumed. Sit still, average, subtract. The spread of
//     those samples gives sigma, and sigma sets the drift rate.
//
//  2. INTEGRATION STOPS WHEN THE DEVICE IS STILL. A rotation measurement is
//     seconds of motion inside minutes of holding steady, so refusing to
//     integrate while stationary charges drift only to the seconds that matter.
//     It also makes the reading hold still on screen.
//
//  3. THE ERROR IS REPORTED. driftBoundDeg() is sigma times the time actually
//     spent moving.
//
//  The cross-check: when the rotation axis is horizontal, gravity moves through
//  the body frame by exactly the angle the gyro integrated, by two independent
//  routes. gravityDeg() computes it, and disagreement means the gyro answer is
//  wrong. When the axis is vertical, gravity does not move at all, so there is
//  no check to be had and the caller has to be told rather than left to infer
//  it from a zero.
//
//  Hardware-free; unit-tested on the host.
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
/// The spread matters as much as the mean. A bias measured to within
/// 0.02 deg/s drifts a degree in about a minute of motion; one measured to
/// within 0.5 deg/s drifts a degree in two seconds.
class GyroCal {
public:
    /// Enough samples that the mean beats the noise on it, and few enough that
    /// a person will hold still: about a second at 100 Hz.
    static constexpr int kNeeded = 100;

    void reset();
    /// Feed one sample. Returns true once the estimate is usable.
    bool add(const Vec3& gyroDps);

    int  count() const { return _n; }
    bool ready() const { return _n >= kNeeded; }
    GyroCalibration result() const;

private:
    Vec3 _sum{};
    Vec3 _sumSq{};
    int  _n = 0;
};

/// Still enough to trust as a zero reference. Generous: a hand holding a device
/// is never truly still, and a threshold tight enough to exclude tremor would
/// never trigger.
bool isStationary(const Vec3& gyroDps, float limitDps = 1.5f);

// -----------------------------------------------------------------------------
//  The gauge
// -----------------------------------------------------------------------------
enum class RotAxis : uint8_t {
    Auto,      ///< lock to whichever body axis the first real motion is about
    Vertical,  ///< about world up: the rotation an accelerometer cannot see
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

    /// Start a new measurement from the current attitude.
    void zero(const Vec3& accelG);

    void update(const Vec3& accelG, const Vec3& gyroDps, float dt);

    /// Signed angle swept since zero.
    ///
    /// Named sweptDeg rather than degrees because Arduino.h carries
    /// `#define degrees(rad)`. This header is Arduino-free so it can be tested
    /// on the host, so a collision stays invisible until an app includes both,
    /// and then arrives as a syntax error inside Arduino.h.
    float sweptDeg() const { return _deg; }
    float rateDps() const { return _rate; }
    float peakDeg() const { return _peak; }
    float turns() const { return _deg / 360.0f; }
    bool  moving() const { return _moving; }

    /// Seconds actually spent rotating since zero. Drift is charged against
    /// this, not against wall time.
    float movingSec() const { return _movingSec; }
    float driftBoundDeg() const { return _cal.sigmaDps * _movingSec; }

    /// Which body axis Auto settled on, or -1 if it has not yet.
    int lockedAxis() const { return _locked; }

    /// The independent answer: how far gravity has moved through the body frame
    /// since zero, in degrees. Unsigned, and meaningless past 180.
    float gravityDeg(const Vec3& accelG) const;

    /// False when the rotation is about the vertical, where gravity is blind
    /// and gravityDeg() reads near zero however far the device has turned.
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
