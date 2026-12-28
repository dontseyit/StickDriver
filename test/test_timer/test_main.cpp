// -----------------------------------------------------------------------------
//  Host tests for Stopwatch.  pio test -e native
//
//  A pause banks exactly what ran. A spent countdown stops at zero. A record
//  from an earlier boot is refused, whichever uptime it was written at.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cstring>

#include "mathx/Stopwatch.h"

using namespace sd;

void setUp(void) {}
void tearDown(void) {}

namespace {

constexpr uint32_t kFiveMin = 5u * 60u * 1000u;

}  // namespace

// -----------------------------------------------------------------------------
//  Running, pausing, resuming
// -----------------------------------------------------------------------------
void test_a_fresh_stopwatch_is_idle_and_empty(void) {
    Stopwatch sw;
    TEST_ASSERT_TRUE(sw.idle());
    TEST_ASSERT_FALSE(sw.running());
    TEST_ASSERT_EQUAL_UINT32(0, sw.elapsedMs(123456));
}

void test_a_running_stopwatch_counts_the_clock(void) {
    Stopwatch sw;
    sw.start(1000);
    TEST_ASSERT_TRUE(sw.running());
    TEST_ASSERT_FALSE(sw.idle());
    TEST_ASSERT_EQUAL_UINT32(0, sw.elapsedMs(1000));
    TEST_ASSERT_EQUAL_UINT32(2500, sw.elapsedMs(3500));
}

void test_a_pause_banks_what_ran_and_nothing_more(void) {
    Stopwatch sw;
    sw.start(1000);
    sw.pause(4000);
    TEST_ASSERT_FALSE(sw.running());
    // The clock moves on; a paused stopwatch does not.
    TEST_ASSERT_EQUAL_UINT32(3000, sw.elapsedMs(4000));
    TEST_ASSERT_EQUAL_UINT32(3000, sw.elapsedMs(999999));
}

/// Time banked is not idle, even stopped.
void test_a_paused_stopwatch_holding_time_is_not_idle(void) {
    Stopwatch sw;
    sw.start(0);
    sw.pause(1000);
    TEST_ASSERT_FALSE(sw.running());
    TEST_ASSERT_FALSE(sw.idle());
}

void test_a_resume_adds_to_what_was_banked(void) {
    Stopwatch sw;
    sw.start(1000);
    sw.pause(4000);     // 3 s banked
    sw.start(10000);    // paused for 6 s, which must not count
    TEST_ASSERT_EQUAL_UINT32(3500, sw.elapsedMs(10500));
    sw.pause(11000);
    TEST_ASSERT_EQUAL_UINT32(4000, sw.elapsedMs(50000));
}

void test_two_starts_in_a_row_do_not_restart_the_run(void) {
    Stopwatch sw;
    sw.start(1000);
    sw.start(5000);   // ignored: it is already running
    TEST_ASSERT_EQUAL_UINT32(5000, sw.elapsedMs(6000));
}

void test_a_second_pause_banks_nothing_twice(void) {
    Stopwatch sw;
    sw.start(1000);
    sw.pause(3000);
    sw.pause(9000);
    TEST_ASSERT_EQUAL_UINT32(2000, sw.elapsedMs(9000));
}

void test_a_reset_empties_it(void) {
    Stopwatch sw;
    sw.start(1000);
    sw.pause(9000);
    sw.reset();
    TEST_ASSERT_TRUE(sw.idle());
    TEST_ASSERT_EQUAL_UINT32(0, sw.elapsedMs(9000));
}

void test_the_clock_wrapping_costs_nothing(void) {
    Stopwatch sw;
    const uint32_t nearEnd = 0xFFFFF000u;
    sw.start(nearEnd);
    // 0x2000 ms later, 0x1000 of it past the wrap.
    TEST_ASSERT_EQUAL_UINT32(0x2000, sw.elapsedMs(nearEnd + 0x2000));
    sw.pause(nearEnd + 0x2000);
    TEST_ASSERT_EQUAL_UINT32(0x2000, sw.elapsedMs(0));
}

// -----------------------------------------------------------------------------
//  Counting down
// -----------------------------------------------------------------------------
void test_a_countdown_reports_what_is_left(void) {
    Stopwatch sw;
    sw.start(1000);
    TEST_ASSERT_EQUAL_UINT32(kFiveMin, sw.remainingMs(1000, kFiveMin));
    TEST_ASSERT_EQUAL_UINT32(kFiveMin - 60000, sw.remainingMs(61000, kFiveMin));
    // The millisecond before the deadline is not the deadline.
    TEST_ASSERT_EQUAL_UINT32(1, sw.remainingMs(1000 + kFiveMin - 1, kFiveMin));
}

void test_a_spent_countdown_stops_at_zero(void) {
    Stopwatch sw;
    sw.start(0);
    TEST_ASSERT_EQUAL_UINT32(0, sw.remainingMs(kFiveMin, kFiveMin));
    // Well past the deadline: still zero, never a wrapped near-infinity.
    TEST_ASSERT_EQUAL_UINT32(0, sw.remainingMs(kFiveMin * 10, kFiveMin));
}

/// Paused with the whole target banked still reads as spent.
void test_a_countdown_paused_on_its_deadline_reads_zero(void) {
    Stopwatch sw;
    sw.start(0);
    sw.pause(kFiveMin + 40);   // a tick late, as the device pauses it
    TEST_ASSERT_EQUAL_UINT32(0, sw.remainingMs(kFiveMin + 40, kFiveMin));
    TEST_ASSERT_EQUAL_UINT32(0, sw.remainingMs(999999999, kFiveMin));
}

void test_a_paused_countdown_holds_its_remainder(void) {
    Stopwatch sw;
    sw.start(0);
    sw.pause(60000);
    TEST_ASSERT_EQUAL_UINT32(kFiveMin - 60000, sw.remainingMs(999999, kFiveMin));
}

void test_a_countdown_counts_across_the_clock_wrapping(void) {
    Stopwatch sw;
    sw.start(0xFFFFF000u);
    TEST_ASSERT_EQUAL_UINT32(kFiveMin - 0x2000,
                             sw.remainingMs(0xFFFFF000u + 0x2000, kFiveMin));
}

// -----------------------------------------------------------------------------
//  Surviving the app being left, but not a reboot
// -----------------------------------------------------------------------------
void test_a_restored_countdown_goes_on_counting(void) {
    Stopwatch sw;
    sw.start(1000);
    Stopwatch back;
    back.restore(sw.state());
    TEST_ASSERT_TRUE(back.running());
    TEST_ASSERT_EQUAL_UINT32(kFiveMin - 90000, back.remainingMs(91000, kFiveMin));
}

void test_a_restored_pause_is_still_paused(void) {
    Stopwatch sw;
    sw.start(1000);
    sw.pause(31000);
    Stopwatch back;
    back.restore(sw.state());
    TEST_ASSERT_FALSE(back.running());
    TEST_ASSERT_FALSE(back.idle());
    TEST_ASSERT_EQUAL_UINT32(30000, back.elapsedMs(500000));
}

void test_a_record_from_this_boot_is_good(void) {
    TEST_ASSERT_TRUE(restorable(7, 7, 1000, 1000));
    TEST_ASSERT_TRUE(restorable(7, 7, 1000, 60000));
}

/// The uptime stamp alone cannot see this: the second boot is further along
/// than the first was when it wrote the record.
void test_a_record_from_a_shorter_earlier_boot_is_refused(void) {
    TEST_ASSERT_FALSE(restorable(7, 8, 40000, 120000));
}

void test_a_record_written_later_than_now_is_refused(void) {
    // A clock that has gone backwards is not this boot's, whatever it says.
    TEST_ASSERT_FALSE(restorable(7, 7, 600000, 3000));
}

// -----------------------------------------------------------------------------
//  What the panel shows
// -----------------------------------------------------------------------------
void test_a_clock_under_an_hour_is_minutes_and_seconds(void) {
    char b[16];
    writeClock(b, sizeof(b), 0);
    TEST_ASSERT_EQUAL_STRING("0:00", b);
    writeClock(b, sizeof(b), 5u * 60u * 1000u);
    TEST_ASSERT_EQUAL_STRING("5:00", b);
    writeClock(b, sizeof(b), 59u * 60u * 1000u + 59u * 1000u);
    TEST_ASSERT_EQUAL_STRING("59:59", b);
}

void test_an_hour_grows_a_field(void) {
    char b[16];
    writeClock(b, sizeof(b), 3600u * 1000u);
    TEST_ASSERT_EQUAL_STRING("1:00:00", b);
    writeClock(b, sizeof(b), 7200u * 1000u - 1000u);
    TEST_ASSERT_EQUAL_STRING("1:59:59", b);
}

void test_a_countdown_rounds_up_and_a_stopwatch_down(void) {
    char b[16];
    // The first instant of a five-minute countdown reads 5:00, and its last
    // part-second 0:01.
    writeClock(b, sizeof(b), kFiveMin - 1, Round::Up);
    TEST_ASSERT_EQUAL_STRING("5:00", b);
    writeClock(b, sizeof(b), 1, Round::Up);
    TEST_ASSERT_EQUAL_STRING("0:01", b);
    writeClock(b, sizeof(b), 0, Round::Up);
    TEST_ASSERT_EQUAL_STRING("0:00", b);

    writeClock(b, sizeof(b), 1999, Round::Down);
    TEST_ASSERT_EQUAL_STRING("0:01", b);
}

void test_hours_and_minutes_make_a_duration(void) {
    TEST_ASSERT_EQUAL_UINT32(0u, hmToMs(0, 0));
    TEST_ASSERT_EQUAL_UINT32(kFiveMin, hmToMs(0, 5));
    TEST_ASSERT_EQUAL_UINT32(5400u * 1000u, hmToMs(1, 30));
}

void test_the_hundredths_are_the_rest_of_the_second(void) {
    char b[8];
    writeHundredths(b, sizeof(b), 1234);
    TEST_ASSERT_EQUAL_STRING(".23", b);
    writeHundredths(b, sizeof(b), 1000);
    TEST_ASSERT_EQUAL_STRING(".00", b);
    writeHundredths(b, sizeof(b), 999);
    TEST_ASSERT_EQUAL_STRING(".99", b);
}

/// The readout has to fit. Font7 draws seven glyphs inside 240 px and no more,
/// so no field may gain a digit it does not need.
void test_no_readout_runs_past_seven_glyphs(void) {
    char b[16];
    writeClock(b, sizeof(b), hmToMs(kMaxHours, 59), Round::Up);   // the longest countdown
    TEST_ASSERT_EQUAL_STRING("9:59:00", b);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(7, strlen(b));

    writeClock(b, sizeof(b), 0);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(7, strlen(b));
}

int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_a_fresh_stopwatch_is_idle_and_empty);
    RUN_TEST(test_a_running_stopwatch_counts_the_clock);
    RUN_TEST(test_a_pause_banks_what_ran_and_nothing_more);
    RUN_TEST(test_a_paused_stopwatch_holding_time_is_not_idle);
    RUN_TEST(test_a_resume_adds_to_what_was_banked);
    RUN_TEST(test_two_starts_in_a_row_do_not_restart_the_run);
    RUN_TEST(test_a_second_pause_banks_nothing_twice);
    RUN_TEST(test_a_reset_empties_it);
    RUN_TEST(test_the_clock_wrapping_costs_nothing);

    RUN_TEST(test_a_countdown_reports_what_is_left);
    RUN_TEST(test_a_spent_countdown_stops_at_zero);
    RUN_TEST(test_a_countdown_paused_on_its_deadline_reads_zero);
    RUN_TEST(test_a_paused_countdown_holds_its_remainder);
    RUN_TEST(test_a_countdown_counts_across_the_clock_wrapping);

    RUN_TEST(test_a_restored_countdown_goes_on_counting);
    RUN_TEST(test_a_restored_pause_is_still_paused);
    RUN_TEST(test_a_record_from_this_boot_is_good);
    RUN_TEST(test_a_record_from_a_shorter_earlier_boot_is_refused);
    RUN_TEST(test_a_record_written_later_than_now_is_refused);

    RUN_TEST(test_a_clock_under_an_hour_is_minutes_and_seconds);
    RUN_TEST(test_an_hour_grows_a_field);
    RUN_TEST(test_a_countdown_rounds_up_and_a_stopwatch_down);
    RUN_TEST(test_hours_and_minutes_make_a_duration);
    RUN_TEST(test_the_hundredths_are_the_rest_of_the_second);
    RUN_TEST(test_no_readout_runs_past_seven_glyphs);

    return UNITY_END();
}
