// -----------------------------------------------------------------------------
//  Host tests for the level's screen directions.  pio test -e native -f test_screentilt
//
//  Each case builds the gravity a device would read in a pose described in
//  screen terms, runs it through the inclinometer, and checks which way the
//  vial moves. The frame is the one ScreenTilt.h states: at rotation 1,
//  screen-right is -Y, screen-up is +X and +Z points out of the screen.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cmath>

#include "mathx/Inclinometer.h"
#include "mathx/ScreenTilt.h"

using namespace sd;

namespace {

constexpr float kDeg = 10.0f;
const float     kS   = std::sin(kDeg * 3.14159265f / 180.0f);
const float     kC   = std::cos(kDeg * 3.14159265f / 180.0f);

ScreenTilt tiltFor(const Face& face, const Vec3& gravity) {
    Inclinometer inc;
    inc.setFace(face);
    const LevelReading r = inc.solveUnit(gravity);
    return screenTilt(face, r.tiltA, r.tiltB);
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

void test_flat_with_the_right_end_raised_moves_the_bubble_right(void) {
    const ScreenTilt t = tiltFor(Face{2, 1.0f}, Vec3{0.0f, -kS, kC});
    TEST_ASSERT_FLOAT_WITHIN(0.05f, kDeg, t.across);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.0f, t.up);
}

void test_flat_with_the_top_edge_raised_moves_the_bubble_up(void) {
    const ScreenTilt t = tiltFor(Face{2, 1.0f}, Vec3{kS, 0.0f, kC});
    TEST_ASSERT_FLOAT_WITHIN(0.05f, kDeg, t.up);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.0f, t.across);
}

void test_upright_with_the_right_end_raised_moves_the_bubble_right(void) {
    const ScreenTilt t = tiltFor(Face{0, 1.0f}, Vec3{kC, -kS, 0.0f});
    TEST_ASSERT_FLOAT_WITHIN(0.05f, kDeg, t.across);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.0f, t.up);
}

void test_upright_leaning_back_moves_the_bubble_up(void) {
    const ScreenTilt t = tiltFor(Face{0, 1.0f}, Vec3{kC, 0.0f, kS});
    TEST_ASSERT_FLOAT_WITHIN(0.05f, kDeg, t.up);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.0f, t.across);
}

void test_on_its_end_the_two_tilts_still_land_on_the_screen_axes(void) {
    // With the device on its right end, the screen's horizontal is vertical in
    // the world. The out-of-screen axis then takes the across slot.
    const ScreenTilt back = tiltFor(Face{1, 1.0f}, Vec3{0.0f, kC, kS});
    TEST_ASSERT_FLOAT_WITHIN(0.05f, kDeg, back.across);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.0f, back.up);

    const ScreenTilt top = tiltFor(Face{1, 1.0f}, Vec3{kS, kC, 0.0f});
    TEST_ASSERT_FLOAT_WITHIN(0.05f, kDeg, top.up);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.0f, top.across);
}

void test_poses_are_named_by_how_the_device_rests(void) {
    TEST_ASSERT_EQUAL_STRING("FLAT", poseName(Face{2, 1.0f}));
    TEST_ASSERT_EQUAL_STRING("FACE DOWN", poseName(Face{2, -1.0f}));
    TEST_ASSERT_EQUAL_STRING("UPRIGHT", poseName(Face{0, 1.0f}));
    TEST_ASSERT_EQUAL_STRING("UPSIDE DOWN", poseName(Face{0, -1.0f}));
    TEST_ASSERT_EQUAL_STRING("ON END", poseName(Face{1, 1.0f}));
    TEST_ASSERT_EQUAL_STRING("ON END", poseName(Face{1, -1.0f}));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_flat_with_the_right_end_raised_moves_the_bubble_right);
    RUN_TEST(test_flat_with_the_top_edge_raised_moves_the_bubble_up);
    RUN_TEST(test_upright_with_the_right_end_raised_moves_the_bubble_right);
    RUN_TEST(test_upright_leaning_back_moves_the_bubble_up);
    RUN_TEST(test_on_its_end_the_two_tilts_still_land_on_the_screen_axes);
    RUN_TEST(test_poses_are_named_by_how_the_device_rests);
    return UNITY_END();
}
