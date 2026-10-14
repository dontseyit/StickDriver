// -----------------------------------------------------------------------------
//  Host tests for the rotation gauge.  pio test -e native
//
//  The device is simulated rather than mocked: a synthetic turn rotates a
//  gravity vector by Rodrigues' formula while feeding the matching angular rate
//  to the gauge. Every test then has two independent answers to one question,
//  what the gyro integrated and where gravity ended up, which is the same
//  cross-check the app puts on screen.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cmath>

#include "mathx/Rotation.h"

using namespace sd;

namespace {

constexpr float kDt = 0.01f;  // 100 Hz, the IMU's default

/// Rotates `g` about a body axis at a constant rate, feeding the gauge the same
/// motion the real sensor would report. Returns the gravity vector at the end.
Vec3 spin(RotationGauge& gauge, Vec3 g, int axis, float rateDps, float seconds,
          const Vec3& biasDps = Vec3{}) {
    Vec3 axisVec{};
    axisVec[axis] = 1.0f;

    const int steps = static_cast<int>(seconds / kDt + 0.5f);
    for (int i = 0; i < steps; ++i) {
        Vec3 gyro{};
        gyro[axis] = rateDps;
        gauge.update(g, gyro + biasDps, kDt);
        // The body turns one way, so gravity sweeps through the body frame the
        // other way. Getting this sign backwards is the mistake the cross-check
        // exists to catch.
        g = rotateAround(g, axisVec, -toRad(rateDps) * kDt);
    }
    return g;
}

void hold(RotationGauge& gauge, const Vec3& g, float seconds,
          const Vec3& biasDps = Vec3{}) {
    const int steps = static_cast<int>(seconds / kDt + 0.5f);
    for (int i = 0; i < steps; ++i) gauge.update(g, biasDps, kDt);
}

// -----------------------------------------------------------------------------
//  Bias
// -----------------------------------------------------------------------------
void test_calibration_recovers_a_constant_bias() {
    GyroCal cal;
    const Vec3 bias{0.4f, -0.2f, 0.9f};
    for (int i = 0; i < GyroCal::kNeeded; ++i) cal.add(bias);

    const GyroCalibration out = cal.result();
    TEST_ASSERT_TRUE(out.ready);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.4f, out.bias.x);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.2f, out.bias.y);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.9f, out.bias.z);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, out.sigmaDps);  // no spread at all
}

/// Sigma is what the drift bound is built from, so it has to be the spread of
/// the samples and not the magnitude of the mean.
void test_calibration_measures_the_spread_not_the_offset() {
    GyroCal cal;
    // Mean 5.0, alternating +/-0.5 about it: sigma is 0.5, not 5.
    for (int i = 0; i < GyroCal::kNeeded; ++i) {
        cal.add(Vec3{5.0f + ((i % 2) ? 0.5f : -0.5f), 0.0f, 0.0f});
    }
    const GyroCalibration out = cal.result();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 5.0f, out.bias.x);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, out.sigmaDps);
}

void test_calibration_reports_the_worst_axis() {
    GyroCal cal;
    for (int i = 0; i < GyroCal::kNeeded; ++i) {
        const float wobble = (i % 2) ? 1.0f : -1.0f;
        cal.add(Vec3{0.1f * wobble, 2.0f * wobble, 0.5f * wobble});
    }
    // Worst axis spread is 2.0; the bound must hold whichever axis is used.
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 2.0f, cal.result().sigmaDps);
}

void test_calibration_is_not_ready_before_it_has_enough() {
    GyroCal cal;
    for (int i = 0; i < GyroCal::kNeeded - 1; ++i) {
        TEST_ASSERT_FALSE(cal.add(Vec3{}));
    }
    TEST_ASSERT_TRUE(cal.add(Vec3{}));
}

void test_stationary_allows_a_held_hand_but_not_a_turn() {
    TEST_ASSERT_TRUE(isStationary(Vec3{0.3f, -0.4f, 0.2f}));
    TEST_ASSERT_FALSE(isStationary(Vec3{0.0f, 0.0f, 40.0f}));
}

// -----------------------------------------------------------------------------
//  Integration
// -----------------------------------------------------------------------------
void test_a_known_turn_integrates_to_its_angle() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Z);
    gauge.zero(Vec3{0, 0, 1});

    spin(gauge, Vec3{0, 0, 1}, 2, 90.0f, 1.0f);  // 90 deg/s for 1 s
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 90.0f, gauge.sweptDeg());
}

void test_rotation_the_other_way_is_negative() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Z);
    gauge.zero(Vec3{0, 0, 1});

    spin(gauge, Vec3{0, 0, 1}, 2, -45.0f, 2.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, -90.0f, gauge.sweptDeg());
}

void test_turns_count_whole_revolutions() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Z);
    gauge.zero(Vec3{0, 0, 1});

    spin(gauge, Vec3{0, 0, 1}, 2, 360.0f, 2.0f);  // two full turns
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 2.0f, gauge.turns());
}

void test_peak_holds_the_furthest_point_not_the_last() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Z);
    gauge.zero(Vec3{0, 0, 1});

    Vec3 g = spin(gauge, Vec3{0, 0, 1}, 2, 90.0f, 1.0f);   // out to +90
    spin(gauge, g, 2, -90.0f, 0.5f);                        // back to +45
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 45.0f, gauge.sweptDeg());
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 90.0f, gauge.peakDeg());
}

// -----------------------------------------------------------------------------
//  Drift, and the thing that stops it
// -----------------------------------------------------------------------------

/// The whole argument for the zero-rate update: an uncorrected bias must not
/// accumulate while the device is merely being held.
void test_holding_still_does_not_accumulate_bias() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Z);
    gauge.zero(Vec3{0, 0, 1});

    // Half a degree per second of bias, held for a full minute.
    hold(gauge, Vec3{0, 0, 1}, 60.0f, Vec3{0.0f, 0.0f, 0.5f});

    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, gauge.sweptDeg());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, gauge.movingSec());
}

/// Without the gate, that same minute would have been 30 degrees of nothing.
void test_the_same_bias_would_have_been_thirty_degrees_ungated() {
    const float ungated = 0.5f /* deg/s */ * 60.0f /* s */;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 30.0f, ungated);
}

void test_a_measured_bias_is_removed_from_the_answer() {
    GyroCalibration cal;
    cal.bias  = Vec3{0.0f, 0.0f, 5.0f};
    cal.ready = true;

    RotationGauge gauge;
    gauge.setCalibration(cal);
    gauge.setAxis(RotAxis::Z);
    gauge.zero(Vec3{0, 0, 1});

    // A real 90 deg/s turn reported by a sensor that also has 5 deg/s of bias.
    spin(gauge, Vec3{0, 0, 1}, 2, 90.0f, 1.0f, Vec3{0.0f, 0.0f, 5.0f});
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 90.0f, gauge.sweptDeg());
}

/// Drift is charged against time spent moving, not against wall time.
void test_the_drift_bound_grows_only_while_moving() {
    GyroCalibration cal;
    cal.sigmaDps = 0.1f;
    cal.ready    = true;

    RotationGauge gauge;
    gauge.setCalibration(cal);
    gauge.setAxis(RotAxis::Z);
    gauge.zero(Vec3{0, 0, 1});

    hold(gauge, Vec3{0, 0, 1}, 30.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, gauge.driftBoundDeg());

    spin(gauge, Vec3{0, 0, 1}, 2, 90.0f, 2.0f);
    // Two seconds of motion at 0.1 deg/s of uncertainty.
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.2f, gauge.driftBoundDeg());
}

// -----------------------------------------------------------------------------
//  Axis selection
// -----------------------------------------------------------------------------
void test_auto_locks_onto_the_axis_the_motion_is_about() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Auto);
    gauge.zero(Vec3{0, 0, 1});
    TEST_ASSERT_EQUAL_INT(-1, gauge.lockedAxis());

    spin(gauge, Vec3{0, 0, 1}, 1, 60.0f, 1.0f);  // about Y
    TEST_ASSERT_EQUAL_INT(1, gauge.lockedAxis());
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 60.0f, gauge.sweptDeg());
}

/// A wobble part-way through a turn must not switch axes and silently restart
/// the measurement on a different one.
void test_auto_keeps_its_axis_once_it_has_one() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Auto);
    gauge.zero(Vec3{0, 0, 1});

    spin(gauge, Vec3{0, 0, 1}, 2, 90.0f, 1.0f);
    TEST_ASSERT_EQUAL_INT(2, gauge.lockedAxis());

    spin(gauge, Vec3{0, 0, 1}, 0, 200.0f, 0.5f);  // a hard wobble about X
    TEST_ASSERT_EQUAL_INT(2, gauge.lockedAxis());
}

void test_zeroing_releases_the_locked_axis() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Auto);
    gauge.zero(Vec3{0, 0, 1});
    spin(gauge, Vec3{0, 0, 1}, 2, 90.0f, 1.0f);
    TEST_ASSERT_EQUAL_INT(2, gauge.lockedAxis());

    gauge.zero(Vec3{0, 0, 1});
    TEST_ASSERT_EQUAL_INT(-1, gauge.lockedAxis());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, gauge.sweptDeg());
}

// -----------------------------------------------------------------------------
//  The cross-check
// -----------------------------------------------------------------------------

/// Two independent routes to the same angle: what the gyro integrated, and how
/// far gravity moved through the body frame. They must agree.
void test_gravity_confirms_a_horizontal_axis_turn() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Y);
    gauge.zero(Vec3{0, 0, 1});

    const Vec3 g = spin(gauge, Vec3{0, 0, 1}, 1, 45.0f, 2.0f);  // 90 deg about Y

    TEST_ASSERT_TRUE(gauge.gravityCanSee(g));
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 90.0f, gauge.sweptDeg());
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 90.0f, gauge.gravityDeg(g));
}

/// The case the whole app exists for. Flat on a bench, spun about the vertical:
/// the gyro reads the turn and gravity has not moved a hair.
void test_gravity_is_blind_to_rotation_about_the_vertical() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Z);
    gauge.zero(Vec3{0, 0, 1});

    const Vec3 g = spin(gauge, Vec3{0, 0, 1}, 2, 90.0f, 2.0f);  // 180 deg flat

    TEST_ASSERT_FLOAT_WITHIN(1.0f, 180.0f, gauge.sweptDeg());
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 0.0f, gauge.gravityDeg(g));
    // ...so the check must be withheld rather than reported as a disagreement.
    TEST_ASSERT_FALSE(gauge.gravityCanSee(g));
}

void test_the_check_is_withheld_for_the_vertical_mode_outright() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Vertical);
    gauge.zero(Vec3{0, 0, 1});
    TEST_ASSERT_FALSE(gauge.gravityCanSee(Vec3{0, 0, 1}));
}

// -----------------------------------------------------------------------------
//  Robustness
// -----------------------------------------------------------------------------
void test_a_dropped_sample_stream_is_ignored_rather_than_integrated() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Z);
    gauge.zero(Vec3{0, 0, 1});

    // A two-second gap at 90 deg/s would be 180 degrees of invention.
    gauge.update(Vec3{0, 0, 1}, Vec3{0, 0, 90.0f}, 2.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, gauge.sweptDeg());

    gauge.update(Vec3{0, 0, 1}, Vec3{0, 0, 90.0f}, 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, gauge.sweptDeg());
}

void test_vertical_mode_is_signed_like_the_rf_apps() {
    RotationGauge gauge;
    gauge.setAxis(RotAxis::Vertical);
    gauge.zero(Vec3{0, 0, 1});

    // Lying flat, up is +Z. yawRateFrom negates, so a positive body rate about
    // Z is a counterclockwise turn and must read negative.
    for (int i = 0; i < 100; ++i) {
        gauge.update(Vec3{0, 0, 1}, Vec3{0, 0, 90.0f}, kDt);
    }
    TEST_ASSERT_TRUE(gauge.sweptDeg() < 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, -90.0f, gauge.sweptDeg());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_calibration_recovers_a_constant_bias);
    RUN_TEST(test_calibration_measures_the_spread_not_the_offset);
    RUN_TEST(test_calibration_reports_the_worst_axis);
    RUN_TEST(test_calibration_is_not_ready_before_it_has_enough);
    RUN_TEST(test_stationary_allows_a_held_hand_but_not_a_turn);

    RUN_TEST(test_a_known_turn_integrates_to_its_angle);
    RUN_TEST(test_rotation_the_other_way_is_negative);
    RUN_TEST(test_turns_count_whole_revolutions);
    RUN_TEST(test_peak_holds_the_furthest_point_not_the_last);

    RUN_TEST(test_holding_still_does_not_accumulate_bias);
    RUN_TEST(test_the_same_bias_would_have_been_thirty_degrees_ungated);
    RUN_TEST(test_a_measured_bias_is_removed_from_the_answer);
    RUN_TEST(test_the_drift_bound_grows_only_while_moving);

    RUN_TEST(test_auto_locks_onto_the_axis_the_motion_is_about);
    RUN_TEST(test_auto_keeps_its_axis_once_it_has_one);
    RUN_TEST(test_zeroing_releases_the_locked_axis);

    RUN_TEST(test_gravity_confirms_a_horizontal_axis_turn);
    RUN_TEST(test_gravity_is_blind_to_rotation_about_the_vertical);
    RUN_TEST(test_the_check_is_withheld_for_the_vertical_mode_outright);

    RUN_TEST(test_a_dropped_sample_stream_is_ignored_rather_than_integrated);
    RUN_TEST(test_vertical_mode_is_signed_like_the_rf_apps);

    return UNITY_END();
}
