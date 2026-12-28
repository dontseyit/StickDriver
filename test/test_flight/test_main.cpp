// -----------------------------------------------------------------------------
//  Host tests for the throw detector.  pio test -e native -f test_flight
//
//  The arithmetic must be g t^2 / 8, or every height the app prints is wrong by
//  a constant factor. A drop must be refused. It is also free fall with a
//  duration, and the formula would give it a wrong height.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cmath>
#include <initializer_list>

#include "mathx/Flight.h"

using namespace sd;

namespace {

/// The rate the app runs the BMI270 at.
constexpr uint32_t kDtUs = 2500;   // 400 Hz

struct Rig {
    FlightDetector det;
    uint32_t       t     = 1000000;
    Throw          last{};
    int            count = 0;

    /// Feeds a steady level for `ms`, collecting anything that completes.
    void feed(float g, uint32_t ms, float spin = 0.0f) {
        const uint32_t n = ms * 1000u / kDtUs;
        for (uint32_t i = 0; i < n; ++i) {
            Throw out;
            if (det.update(g, spin, t, out)) {
                last = out;
                ++count;
            }
            t += kDtUs;
        }
    }

    /// A throw that stays in the air for `airMs` and is caught. The stroke
    /// makes it a throw and not a drop.
    void throwIt(uint32_t airMs, float spin = 0.0f, float catchG = 14.0f) {
        feed(1.0f, 100);          // held
        feed(3.0f, 150);          // the stroke
        feed(0.8f, 10);           // letting go
        feed(0.02f, airMs, spin); // weightless
        feed(catchG, 60);         // caught
        feed(1.0f, 200);          // held again
    }
};

}  // namespace

// -----------------------------------------------------------------------------
//  The arithmetic
// -----------------------------------------------------------------------------
void test_a_second_in_the_air_is_a_metre_and_a_quarter(void) {
    // g/8 = 1.2258. Every height the app prints scales with it.
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.2258f, throwHeightM(1000000));
}

void test_height_goes_as_the_square_of_the_time(void) {
    const float one = throwHeightM(1000000);
    const float two = throwHeightM(2000000);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.0f * one, two);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, one / 4.0f, throwHeightM(500000));
}

void test_the_height_and_the_time_invert_each_other(void) {
    for (float h = 0.2f; h < 4.0f; h += 0.31f) {
        TEST_ASSERT_FLOAT_WITHIN(0.002f, h, throwHeightM(throwAirUsFor(h)));
    }
    TEST_ASSERT_EQUAL_UINT32(0, throwAirUsFor(0.0f));
    TEST_ASSERT_EQUAL_UINT32(0, throwAirUsFor(-1.0f));
}

// -----------------------------------------------------------------------------
//  A throw
// -----------------------------------------------------------------------------
void test_a_thrown_and_caught_device_reports_its_height(void) {
    Rig r;
    r.throwIt(1000);

    TEST_ASSERT_EQUAL_INT(1, r.count);
    TEST_ASSERT_TRUE(r.last.valid);
    // The edges land on sample boundaries, so the duration is exact here. On
    // hardware each end is uncertain by one sample period, and the two errors
    // partly cancel.
    TEST_ASSERT_UINT32_WITHIN(kDtUs, 1000000, r.last.airUs);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.2258f, r.last.heightM);
}

void test_the_stroke_and_the_catch_are_both_reported(void) {
    Rig r;
    r.throwIt(800, /*spin*/ 0.0f, /*catchG*/ 18.0f);

    TEST_ASSERT_EQUAL_INT(1, r.count);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 3.0f, r.last.launchG);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 18.0f, r.last.catchG);
}

void test_the_peak_spin_in_flight_is_kept(void) {
    Rig r;
    r.feed(1.0f, 100);
    r.feed(3.0f, 150);
    r.feed(0.8f, 10);
    r.feed(0.02f, 300, 120.0f);
    r.feed(0.02f, 200, 640.0f);   // the fast part
    r.feed(0.02f, 300, 90.0f);
    r.feed(14.0f, 60);
    r.feed(1.0f, 200);

    TEST_ASSERT_EQUAL_INT(1, r.count);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 640.0f, r.last.spinDps);
    // It is past spinWarnDps, where the app flags the result.
    TEST_ASSERT_TRUE(r.last.spinDps > r.det.config().spinWarnDps);
}

void test_two_throws_in_a_row_both_register(void) {
    Rig r;
    r.throwIt(600);
    r.throwIt(900);

    TEST_ASSERT_EQUAL_INT(2, r.count);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, throwHeightM(900000), r.last.heightM);
}

// -----------------------------------------------------------------------------
//  What is refused
// -----------------------------------------------------------------------------
void test_a_drop_is_not_a_throw(void) {
    // The same free fall and the same duration, with no stroke before it. An
    // answer would report a quarter of the drop height as an apogee.
    Rig r;
    r.feed(1.0f, 400);
    r.feed(0.02f, 1000);
    r.feed(14.0f, 60);
    r.feed(1.0f, 200);

    TEST_ASSERT_EQUAL_INT(0, r.count);
}

void test_a_lift_and_release_is_not_a_throw_either(void) {
    // 1.2 g is a gentle lift and an open hand. That is a drop from higher up,
    // and the formula does not apply to it either.
    Rig r;
    r.feed(1.0f, 200);
    r.feed(1.2f, 200);
    r.feed(0.02f, 700);
    r.feed(10.0f, 60);
    r.feed(1.0f, 200);

    TEST_ASSERT_EQUAL_INT(0, r.count);
}

void test_a_stale_stroke_does_not_arm_a_later_fall(void) {
    // A stroke, a rest longer than the launch window, then a drop. The old
    // stroke must not arm the drop.
    Rig r;
    r.feed(1.0f, 100);
    r.feed(3.0f, 150);
    r.feed(1.0f, 900);        // longer than the launch window
    r.feed(0.02f, 800);
    r.feed(12.0f, 60);
    r.feed(1.0f, 200);

    TEST_ASSERT_EQUAL_INT(0, r.count);
}

void test_a_knock_is_too_short_to_be_a_throw(void) {
    Rig r;
    r.throwIt(80);            // 80 ms is 8 mm
    TEST_ASSERT_EQUAL_INT(0, r.count);
}

void test_a_fall_nobody_could_have_caught_is_refused(void) {
    Rig r;
    r.throwIt(4000);          // four seconds is twenty metres
    TEST_ASSERT_EQUAL_INT(0, r.count);
}

void test_a_refused_flight_leaves_the_detector_ready(void) {
    // A rejection must leave the same state as a success, so a refused throw
    // does not affect the next one.
    Rig r;
    r.throwIt(80);
    TEST_ASSERT_EQUAL_INT(0, r.count);
    r.throwIt(700);
    TEST_ASSERT_EQUAL_INT(1, r.count);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, throwHeightM(700000), r.last.heightM);
}

// -----------------------------------------------------------------------------
//  Each refusal names its reason
// -----------------------------------------------------------------------------
void test_a_drop_says_it_was_a_drop(void) {
    Rig r;
    r.feed(1.0f, 400);
    r.feed(0.02f, 1000);
    r.feed(14.0f, 60);

    TEST_ASSERT_EQUAL_INT(0, r.count);
    TEST_ASSERT_EQUAL(ThrowMiss::NoLaunch, r.det.lastMiss());
}

void test_a_tiny_throw_says_it_was_too_small(void) {
    Rig r;
    r.throwIt(80);
    TEST_ASSERT_EQUAL_INT(0, r.count);
    TEST_ASSERT_EQUAL(ThrowMiss::TooShort, r.det.lastMiss());
}

void test_a_fall_too_long_to_catch_says_so(void) {
    Rig r;
    r.throwIt(4000);
    TEST_ASSERT_EQUAL_INT(0, r.count);
    TEST_ASSERT_EQUAL(ThrowMiss::TooLong, r.det.lastMiss());
}

void test_waving_it_about_is_not_announced_as_a_drop(void) {
    // A downward swing crosses the free-fall threshold for a short time. None
    // of the crossings may be reported as a drop.
    Rig r;
    for (int i = 0; i < 6; ++i) {
        r.feed(1.4f, 60);
        r.feed(0.2f, 50);    // under the threshold, shorter than dropCallUs
    }
    TEST_ASSERT_EQUAL_INT(0, r.count);
    TEST_ASSERT_EQUAL(ThrowMiss::None, r.det.lastMiss());
}

void test_a_good_throw_leaves_nothing_to_complain_about(void) {
    Rig r;
    r.throwIt(900);
    TEST_ASSERT_EQUAL_INT(1, r.count);
    TEST_ASSERT_EQUAL(ThrowMiss::None, r.det.lastMiss());
}

void test_a_complaint_can_be_dismissed(void) {
    Rig r;
    r.feed(1.0f, 400);
    r.feed(0.02f, 800);
    r.feed(14.0f, 60);
    TEST_ASSERT_EQUAL(ThrowMiss::NoLaunch, r.det.lastMiss());
    r.det.clearMiss();
    TEST_ASSERT_EQUAL(ThrowMiss::None, r.det.lastMiss());
}

void test_every_refusal_has_words_and_a_success_has_none(void) {
    TEST_ASSERT_EQUAL_STRING("", throwMissName(ThrowMiss::None));
    for (auto m : {ThrowMiss::NoLaunch, ThrowMiss::TooShort, ThrowMiss::TooLong}) {
        TEST_ASSERT_TRUE(throwMissName(m)[0] != '\0');
    }
}

// -----------------------------------------------------------------------------
//  Bookkeeping
// -----------------------------------------------------------------------------
void test_the_flight_is_visible_while_it_is_happening(void) {
    Rig r;
    r.feed(1.0f, 100);
    r.feed(3.0f, 150);
    r.feed(0.8f, 10);
    TEST_ASSERT_FALSE(r.det.airborne());
    TEST_ASSERT_TRUE(r.det.armed(r.t));

    r.feed(0.02f, 500);
    TEST_ASSERT_TRUE(r.det.airborne());
    TEST_ASSERT_UINT32_WITHIN(2 * kDtUs, 500000, r.det.airborneUs(r.t));

    r.feed(14.0f, 60);
    r.feed(1.0f, 200);
    TEST_ASSERT_FALSE(r.det.airborne());
    TEST_ASSERT_EQUAL_UINT32(0, r.det.airborneUs(r.t));
}

void test_the_clock_wrapping_costs_nothing(void) {
    // micros() wraps every seventy-one minutes. A throw across the wrap must
    // read the same as any other.
    Rig r;
    r.t = 0xFFFFFFFFu - 400000u;   // wraps 140 ms into the flight
    r.throwIt(900);

    TEST_ASSERT_EQUAL_INT(1, r.count);
    TEST_ASSERT_UINT32_WITHIN(kDtUs, 900000, r.last.airUs);
}

void test_nothing_at_rest_is_ever_a_throw(void) {
    Rig r;
    r.feed(1.0f, 5000);
    TEST_ASSERT_EQUAL_INT(0, r.count);
    TEST_ASSERT_FALSE(r.det.airborne());
    TEST_ASSERT_FALSE(r.det.armed(r.t));
}

// -----------------------------------------------------------------------------
int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_a_second_in_the_air_is_a_metre_and_a_quarter);
    RUN_TEST(test_height_goes_as_the_square_of_the_time);
    RUN_TEST(test_the_height_and_the_time_invert_each_other);

    RUN_TEST(test_a_thrown_and_caught_device_reports_its_height);
    RUN_TEST(test_the_stroke_and_the_catch_are_both_reported);
    RUN_TEST(test_the_peak_spin_in_flight_is_kept);
    RUN_TEST(test_two_throws_in_a_row_both_register);

    RUN_TEST(test_a_drop_is_not_a_throw);
    RUN_TEST(test_a_lift_and_release_is_not_a_throw_either);
    RUN_TEST(test_a_stale_stroke_does_not_arm_a_later_fall);
    RUN_TEST(test_a_knock_is_too_short_to_be_a_throw);
    RUN_TEST(test_a_fall_nobody_could_have_caught_is_refused);
    RUN_TEST(test_a_refused_flight_leaves_the_detector_ready);

    RUN_TEST(test_a_drop_says_it_was_a_drop);
    RUN_TEST(test_a_tiny_throw_says_it_was_too_small);
    RUN_TEST(test_a_fall_too_long_to_catch_says_so);
    RUN_TEST(test_waving_it_about_is_not_announced_as_a_drop);
    RUN_TEST(test_a_good_throw_leaves_nothing_to_complain_about);
    RUN_TEST(test_a_complaint_can_be_dismissed);
    RUN_TEST(test_every_refusal_has_words_and_a_success_has_none);

    RUN_TEST(test_the_flight_is_visible_while_it_is_happening);
    RUN_TEST(test_the_clock_wrapping_costs_nothing);
    RUN_TEST(test_nothing_at_rest_is_ever_a_throw);

    return UNITY_END();
}
