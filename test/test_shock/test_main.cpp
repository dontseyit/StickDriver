// -----------------------------------------------------------------------------
//  Host tests for the shock logger and the tilt alarm.
//  pio test -e native -f test_shock
// -----------------------------------------------------------------------------
#include <unity.h>

#include <initializer_list>

#include "mathx/ShockDetect.h"

using namespace sd;

namespace {

/// Gravity as the device reads it after a tilt of `deg` from flat, about a
/// horizontal axis.
Vec3 tiltedBy(float deg) {
    const Vec3 flat{0.0f, 0.0f, 1.0f};
    const Vec3 axis{1.0f, 0.0f, 0.0f};
    return rotateAround(flat, axis, toRad(deg)).normalized();
}

}  // namespace

// -----------------------------------------------------------------------------
//  ShockDetector
// -----------------------------------------------------------------------------
void test_shock_logs_a_peak_with_duration() {
    ShockDetector d;
    ShockDetector::Config c;
    c.thresholdG = 2.0f;
    d.configure(c);
    d.reset();

    ShockEvent ev;
    uint32_t   t = 0;
    for (int i = 0; i < 10; ++i) { TEST_ASSERT_FALSE(d.update({0, 0, 1.0f}, t, ev)); t += 10; }

    bool fired = false;
    for (float g : {2.5f, 4.2f, 3.1f}) {
        if (d.update({0, 0, g}, t, ev)) fired = true;
        t += 10;
    }
    TEST_ASSERT_FALSE_MESSAGE(fired, "fired before the event ended");

    for (int i = 0; i < 5 && !fired; ++i) {
        fired = d.update({0, 0, 1.0f}, t, ev);
        t += 10;
    }
    TEST_ASSERT_TRUE_MESSAGE(fired, "event never closed");
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 4.2f, ev.peakG);
    TEST_ASSERT_FALSE(ev.clipped);
    TEST_ASSERT_TRUE(ev.durMs >= 20);
}

void test_shock_flags_saturation_instead_of_lying() {
    // Past +/-8 g the sensor is pinned and the magnitude is a lower bound, so
    // the event must carry the clipped flag.
    ShockDetector d;
    d.configure(ShockDetector::Config{});
    d.reset();

    ShockEvent ev;
    uint32_t   t = 0;
    d.update({0, 0, 1.0f}, t, ev);
    t += 10;
    for (int i = 0; i < 3; ++i) { d.update({0.0f, 0.0f, 7.99f}, t, ev); t += 10; }

    bool fired = false;
    for (int i = 0; i < 5 && !fired; ++i) { fired = d.update({0, 0, 1.0f}, t, ev); t += 10; }
    TEST_ASSERT_TRUE(fired);
    TEST_ASSERT_TRUE_MESSAGE(ev.clipped, "saturation not reported");
    TEST_ASSERT_TRUE(d.peakClipped());
}

void test_shock_marks_free_fall() {
    ShockDetector d;
    d.configure(ShockDetector::Config{});
    d.reset();

    ShockEvent ev;
    uint32_t   t = 0;
    // A drop: near zero g on the way down, then the impact.
    for (int i = 0; i < 20; ++i) { d.update({0, 0, 0.05f}, t, ev); t += 10; }
    for (int i = 0; i < 3; ++i)  { d.update({0, 0, 5.0f}, t, ev);  t += 10; }
    bool fired = false;
    for (int i = 0; i < 5 && !fired; ++i) { fired = d.update({0, 0, 1.0f}, t, ev); t += 10; }
    TEST_ASSERT_TRUE(fired);
    TEST_ASSERT_TRUE_MESSAGE(ev.freeFall, "drop not detected");
}

void test_shock_holdoff_stops_ringdown_becoming_many_events() {
    ShockDetector d;
    ShockDetector::Config c;
    c.thresholdG = 2.0f;
    c.holdoffMs  = 250;
    d.configure(c);
    d.reset();

    ShockEvent ev;
    uint32_t   t = 0;
    int        events = 0;
    // One impact followed by a ring that keeps crossing the threshold.
    for (int i = 0; i < 40; ++i) {
        const float g = (i % 4 < 2) ? 3.0f : 1.0f;
        if (d.update({0, 0, g}, t, ev)) ++events;
        t += 10;
    }
    TEST_ASSERT_TRUE_MESSAGE(events <= 2, "ring-down logged as many events");
    TEST_ASSERT_TRUE(events >= 1);
}

// -----------------------------------------------------------------------------
//  TiltWatch
// -----------------------------------------------------------------------------
void test_tilt_alarm_trips_only_after_a_sustained_breach() {
    TiltWatch w;
    TiltWatch::Config c;
    c.tiltDeg    = 10.0f;
    c.debounceMs = 250;
    w.configure(c);
    w.arm(tiltedBy(0.0f));

    uint32_t t = 0;
    for (int i = 0; i < 20; ++i) { TEST_ASSERT_FALSE(w.update(tiltedBy(1.0f), t)); t += 10; }

    // A brief knock inside the debounce must not trip it.
    for (int i = 0; i < 10; ++i) { TEST_ASSERT_FALSE(w.update(tiltedBy(30.0f), t)); t += 10; }
    for (int i = 0; i < 10; ++i) { TEST_ASSERT_FALSE(w.update(tiltedBy(0.0f), t)); t += 10; }
    TEST_ASSERT_FALSE(w.triggered());

    bool trip = false;
    for (int i = 0; i < 60 && !trip; ++i) { trip = w.update(tiltedBy(30.0f), t); t += 10; }
    TEST_ASSERT_TRUE_MESSAGE(trip, "sustained tilt did not trip");
    TEST_ASSERT_TRUE(w.triggered());
}

void test_tilt_alarm_latches_until_disarmed() {
    TiltWatch w;
    w.configure(TiltWatch::Config{});
    w.arm(tiltedBy(0.0f));

    uint32_t t = 0;
    for (int i = 0; i < 60; ++i) { w.update(tiltedBy(45.0f), t); t += 10; }
    TEST_ASSERT_TRUE(w.triggered());

    // Putting the device back must not silence the alarm.
    for (int i = 0; i < 60; ++i) { w.update(tiltedBy(0.0f), t); t += 10; }
    TEST_ASSERT_TRUE_MESSAGE(w.triggered(), "alarm cleared itself");

    w.disarm();
    TEST_ASSERT_FALSE(w.triggered());
    TEST_ASSERT_FALSE(w.armed());
}

void test_tilt_alarm_is_inert_until_armed() {
    TiltWatch w;
    w.configure(TiltWatch::Config{});
    uint32_t t = 0;
    for (int i = 0; i < 60; ++i) { t += 10; TEST_ASSERT_FALSE(w.update(tiltedBy(90.0f), t)); }
}

// -----------------------------------------------------------------------------
void setUp() {}
void tearDown() {}

int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_shock_logs_a_peak_with_duration);
    RUN_TEST(test_shock_flags_saturation_instead_of_lying);
    RUN_TEST(test_shock_marks_free_fall);
    RUN_TEST(test_shock_holdoff_stops_ringdown_becoming_many_events);

    RUN_TEST(test_tilt_alarm_trips_only_after_a_sustained_breach);
    RUN_TEST(test_tilt_alarm_latches_until_disarmed);
    RUN_TEST(test_tilt_alarm_is_inert_until_armed);

    return UNITY_END();
}
