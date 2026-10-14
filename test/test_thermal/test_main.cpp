// -----------------------------------------------------------------------------
//  Host tests for the thermal model.  pio test -e native
//
//  The fixture uses measured figures. Idle in a room at 25 C, this board
//  settles with the SoC near 70 C and the BMI270 near 60 C. The mean
//  self-heating is forty degrees.
//
//  The ceiling test fails if kMaxPlateauC clamps that measured plateau.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cmath>

#include "mathx/Thermal.h"

using namespace sd;

namespace {

/// How far above the room this board settles once warmed through. The measured
/// dies sit at 70 C and 60 C in a room at 25 C.
constexpr float kTruePlateau = 40.0f;
/// Time constant of the warm-up, in seconds.
constexpr float kTrueTau = 240.0f;

/// Each die's offset from the mean, set by a real gradient across the board.
/// The SoC dissipates the power and the BMI270 sits downstream of it. Both
/// offsets stay fixed, so the dies rise together.
constexpr float kSocErr = +5.0f;
constexpr float kImuErr = -5.0f;

/// A board that has been running `sinceSec` in a room at `ambient`.
ThermalReading board(float ambient, float sinceSec) {
    const float rise = kTruePlateau * (1.0f - std::exp(-sinceSec / kTrueTau));
    ThermalReading r;
    r.set(TempSource::Soc, ambient + rise + kSocErr);
    r.set(TempSource::Imu, ambient + rise + kImuErr);
    return r;
}

/// Runs a cold start for `seconds`, one sample a second.
void runFromCold(ThermalModel& m, float ambient, int seconds, uint32_t& clock,
                 float startedSec = 0.0f) {
    for (int i = 0; i < seconds; ++i) {
        m.update(board(ambient, startedSec + static_cast<float>(i)), 1.0f, clock++);
    }
}

/// Runs a board that was already warmed through when the session began.
void runFromWarm(ThermalModel& m, float ambient, int seconds, uint32_t& clock) {
    for (int i = 0; i < seconds; ++i) {
        m.update(board(ambient, 100000.0f), 1.0f, clock++);
    }
}

}  // namespace

// -----------------------------------------------------------------------------
//  The reading itself
// -----------------------------------------------------------------------------
void test_a_source_that_did_not_answer_is_not_a_temperature(void) {
    ThermalReading r;
    TEST_ASSERT_EQUAL_INT(0, r.valid());
    r.set(TempSource::Soc, 40.0f);
    TEST_ASSERT_EQUAL_INT(1, r.valid());
    // mean() and coolest() leave out the unanswered sources. They do not count
    // as 0 C.
    TEST_ASSERT_EQUAL_FLOAT(40.0f, r.mean());
    TEST_ASSERT_EQUAL_FLOAT(40.0f, r.coolest());
}

void test_a_nonsense_reading_is_refused(void) {
    ThermalReading r;
    r.set(TempSource::Soc, std::nanf(""));
    r.set(TempSource::Imu, -300.0f);
    r.set(TempSource::Pmic, 1000.0f);
    TEST_ASSERT_EQUAL_INT(0, r.valid());
}

void test_the_mean_averages_what_each_part_is_worth(void) {
    // mean() weights the two dies equally.
    const ThermalReading r = board(25.0f, 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.0f, r.mean());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.0f, r.spread());
}

// -----------------------------------------------------------------------------
//  The spread between the dies
// -----------------------------------------------------------------------------
void test_the_dies_rise_together_so_their_spread_measures_nothing(void) {
    // Forty degrees of self-heating leave the gap between the dies unchanged.
    const ThermalReading cold = board(25.0f, 0.0f);
    const ThermalReading warm = board(25.0f, 100000.0f);

    TEST_ASSERT_FLOAT_WITHIN(0.05f, kTruePlateau, warm.mean() - cold.mean());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, cold.spread(), warm.spread());
}

// -----------------------------------------------------------------------------
//  The cold start
// -----------------------------------------------------------------------------
void test_the_first_reading_of_a_cold_start_is_the_room(void) {
    ThermalModel m;
    uint32_t     clock = 0;
    m.beginSession(true);
    runFromCold(m, 25.0f, 1, clock);

    TEST_ASSERT_TRUE(m.known());
    // The first cold sample is the one instant the dies read the room. The
    // plateau is measured from this anchor, so the model keeps it exactly.
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 25.0f, m.anchorC());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, m.riseC());
}

void test_a_cold_start_proves_itself_by_climbing(void) {
    ThermalModel m;
    uint32_t     clock = 0;
    m.beginSession(true);
    runFromCold(m, 25.0f, 5, clock);
    TEST_ASSERT_FALSE(m.anchored());   // five seconds is too short a climb

    runFromCold(m, 25.0f, 600, clock, 5.0f);
    TEST_ASSERT_TRUE(m.anchored());
}

void test_a_restart_that_says_the_board_was_running_is_never_anchored(void) {
    // beginSession(false) marks a panic or a reflash. The dies may still climb
    // afterwards, and the model never anchors on that climb.
    ThermalModel m;
    uint32_t     clock = 0;
    m.beginSession(false);
    runFromCold(m, 25.0f, 1800, clock);
    TEST_ASSERT_FALSE(m.anchored());
}

void test_a_session_that_never_climbs_concludes_it_started_warm(void) {
    // A battery pulled and put straight back gives a power-on restart on a warm
    // board, so the dies never climb. Once a cold board would have climbed five
    // degrees, the model concludes the start was warm.
    ThermalModel m;
    uint32_t     clock = 0;
    m.setPlateau(kTruePlateau, true);
    m.beginSession(true);
    runFromWarm(m, 25.0f, ThermalModel::kColdVerdictSec + 120, clock);

    TEST_ASSERT_FALSE(m.anchored());
    TEST_ASSERT_FLOAT_WITHIN(0.8f, kTruePlateau, m.riseC());
}

// -----------------------------------------------------------------------------
//  Measuring its own self-heating
// -----------------------------------------------------------------------------
void test_it_measures_its_own_self_heating(void) {
    ThermalModel m;
    uint32_t     clock = 0;
    TEST_ASSERT_FALSE(m.plateauLearned());

    m.beginSession(true);
    runFromCold(m, 25.0f, 2400, clock);

    TEST_ASSERT_TRUE(m.plateauLearned());
    TEST_ASSERT_FLOAT_WITHIN(0.6f, kTruePlateau, m.plateauC());
}

void test_the_ceiling_does_not_clamp_the_board_it_is_meant_to_describe(void) {
    // The stored plateau must match observedClimbC() and sit clear of
    // kMaxPlateauC. The last check fails if the ceiling is set below the
    // measured plateau.
    ThermalModel m;
    uint32_t     clock = 0;
    m.beginSession(true);
    runFromCold(m, 25.0f, 2400, clock);

    TEST_ASSERT_FLOAT_WITHIN(0.6f, kTruePlateau, m.observedClimbC());
    TEST_ASSERT_FLOAT_WITHIN(0.6f, m.observedClimbC(), m.plateauC());
    TEST_ASSERT_TRUE(m.plateauC() < ThermalModel::kMaxPlateauC - 1.0f);
}

void test_a_learned_plateau_carries_a_warm_start(void) {
    // A device switched on already hot uses the plateau learned in an earlier
    // session. riseC() matches the true plateau without a second climb.
    ThermalModel m;
    uint32_t     clock = 0;
    m.beginSession(true);
    runFromCold(m, 25.0f, 2400, clock);
    const float learned = m.plateauC();

    ThermalModel warm;
    warm.setPlateau(learned, true);
    warm.beginSession(false);
    runFromWarm(warm, 25.0f, 60, clock);

    TEST_ASSERT_FLOAT_WITHIN(0.8f, kTruePlateau, warm.riseC());
}

void test_the_rise_is_small_early_and_large_later(void) {
    // Thirty seconds after a cold start the board has made almost none of its
    // own heat. An hour in, it has made nearly all of it.
    ThermalModel m;
    uint32_t     clock = 0;
    m.setPlateau(kTruePlateau, true);
    m.beginSession(true);

    runFromCold(m, 25.0f, 30, clock);
    const float early = m.riseC();
    runFromCold(m, 25.0f, 3600, clock, 30.0f);
    const float late = m.riseC();

    TEST_ASSERT_TRUE(early < 6.0f);
    TEST_ASSERT_TRUE(late > kTruePlateau - 2.0f);
}

void test_the_rise_never_exceeds_what_the_dies_have_risen(void) {
    // A board switched on cold and left idle with the screen dim warms far less
    // than the plateau. riseC() stays at the observed climb.
    ThermalModel m;
    uint32_t     clock = 0;
    m.setPlateau(kTruePlateau, true);
    m.beginSession(true);
    for (int i = 0; i < 240; ++i) {
        // The first sample reads the room and becomes the anchor. Every later
        // sample is half a degree warmer.
        const float warmed = (i == 0) ? 0.0f : 0.5f;
        ThermalReading r;
        r.set(TempSource::Soc, 25.0f + kSocErr + warmed);
        r.set(TempSource::Imu, 25.0f + kImuErr + warmed);
        m.update(r, 1.0f, clock++);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.5f, m.observedClimbC());
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.5f, m.riseC());
}

// -----------------------------------------------------------------------------
//  Partial and bad input
// -----------------------------------------------------------------------------
void test_one_die_is_enough(void) {
    ThermalModel m;
    uint32_t     clock = 0;
    m.beginSession(true);
    for (int i = 0; i < 60; ++i) {
        ThermalReading r;
        r.set(TempSource::Soc, 25.0f);
        m.update(r, 1.0f, clock++);
    }
    TEST_ASSERT_TRUE(m.known());
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 25.0f, m.dieC());
}

void test_a_plateau_from_flash_is_still_clamped(void) {
    // setPlateau() clamps a corrupt stored value to the range 0 to kMaxPlateauC.
    ThermalModel m;
    m.setPlateau(500.0f, true);
    TEST_ASSERT_EQUAL_FLOAT(ThermalModel::kMaxPlateauC, m.plateauC());
    m.setPlateau(-5.0f, true);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, m.plateauC());
}

void test_reset_forgets_what_it_learned(void) {
    ThermalModel m;
    uint32_t     clock = 0;
    m.beginSession(true);
    runFromCold(m, 25.0f, 2400, clock);
    TEST_ASSERT_TRUE(m.plateauLearned());

    m.reset();
    TEST_ASSERT_FALSE(m.known());
    TEST_ASSERT_FALSE(m.plateauLearned());
    TEST_ASSERT_FALSE(m.anchored());
    TEST_ASSERT_EQUAL_FLOAT(ThermalModel::kDefaultPlateauC, m.plateauC());
}

// -----------------------------------------------------------------------------
void setUp() {}
void tearDown() {}

// -- the overheat guard -------------------------------------------------------

void test_a_warm_board_never_trips() {
    uint8_t streak = 0;
    for (int i = 0; i < 100; ++i) {
        TEST_ASSERT_FALSE(overheatTrip(70.0f, true, kOverheatC, streak));
    }
}

void test_one_hot_sample_is_the_sensor_and_not_the_board() {
    uint8_t streak = 0;
    TEST_ASSERT_FALSE(overheatTrip(120.0f, true, kOverheatC, streak));
    TEST_ASSERT_FALSE(overheatTrip(70.0f, true, kOverheatC, streak));
    TEST_ASSERT_EQUAL_UINT8(0, streak);
}

void test_a_board_that_stays_over_the_limit_trips() {
    uint8_t streak = 0;
    for (int i = 1; i < kOverheatSamples; ++i) {
        TEST_ASSERT_FALSE(overheatTrip(96.0f, true, kOverheatC, streak));
    }
    TEST_ASSERT_TRUE(overheatTrip(96.0f, true, kOverheatC, streak));
}

void test_a_sensor_that_stopped_answering_neither_trips_nor_clears() {
    uint8_t streak = 0;
    overheatTrip(96.0f, true, kOverheatC, streak);
    TEST_ASSERT_FALSE(overheatTrip(0.0f, false, kOverheatC, streak));
    TEST_ASSERT_EQUAL_UINT8(1, streak);
}

/// kOverheatC sits well above the hottest die of a board warmed through in a
/// 35 C room.
void test_the_limit_clears_the_warm_board_by_a_wide_margin() {
    const ThermalReading warm = board(35.0f, 3600.0f);
    TEST_ASSERT_TRUE(warm.hottest() < kOverheatC - 10.0f);
}

int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_a_source_that_did_not_answer_is_not_a_temperature);
    RUN_TEST(test_a_nonsense_reading_is_refused);
    RUN_TEST(test_the_mean_averages_what_each_part_is_worth);

    RUN_TEST(test_the_dies_rise_together_so_their_spread_measures_nothing);

    RUN_TEST(test_the_first_reading_of_a_cold_start_is_the_room);
    RUN_TEST(test_a_cold_start_proves_itself_by_climbing);
    RUN_TEST(test_a_restart_that_says_the_board_was_running_is_never_anchored);
    RUN_TEST(test_a_session_that_never_climbs_concludes_it_started_warm);

    RUN_TEST(test_it_measures_its_own_self_heating);
    RUN_TEST(test_the_ceiling_does_not_clamp_the_board_it_is_meant_to_describe);
    RUN_TEST(test_a_learned_plateau_carries_a_warm_start);
    RUN_TEST(test_the_rise_is_small_early_and_large_later);
    RUN_TEST(test_the_rise_never_exceeds_what_the_dies_have_risen);

    RUN_TEST(test_one_die_is_enough);
    RUN_TEST(test_a_plateau_from_flash_is_still_clamped);
    RUN_TEST(test_reset_forgets_what_it_learned);

    RUN_TEST(test_a_warm_board_never_trips);
    RUN_TEST(test_one_hot_sample_is_the_sensor_and_not_the_board);
    RUN_TEST(test_a_board_that_stays_over_the_limit_trips);
    RUN_TEST(test_a_sensor_that_stopped_answering_neither_trips_nor_clears);
    RUN_TEST(test_the_limit_clears_the_warm_board_by_a_wide_margin);

    return UNITY_END();
}
