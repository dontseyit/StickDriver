// -----------------------------------------------------------------------------
//  Host tests for the capability rules.  pio test -e native
//
//  expandImplied() adds the peripherals a request depends on and drops the ones
//  that cannot be powered together. Every request passes through it before
//  anything is switched on.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <initializer_list>

#include "core/Caps.h"

using namespace sd;

namespace {
constexpr bool kLibraryOff = false;
constexpr bool kLibraryOn  = true;

CapMask want(CapMask m) { return expandImplied(m, kLibraryOff); }

/// One past the highest mask of the Cap bits in use. The sweeps below try every
/// mask under it.
constexpr uint32_t kEveryRequest = 1u << 11;
static_assert(caps(Cap::RfPack) == kEveryRequest >> 1,
              "a new Cap bit must widen the sweeps");
}  // namespace

// -----------------------------------------------------------------------------
//  What a request drags up with it
// -----------------------------------------------------------------------------
void test_the_port_brings_the_rail_up_too(void) {
    // PORT.A's 5V pin powers the plugged-in module, and M5Unified leaves that
    // rail off.
    TEST_ASSERT_TRUE(has(want(caps(Cap::PortA)), Cap::Ext5V));
}

void test_infrared_brings_the_rail_up_too(void) {
    // The infrared LED and receiver are powered from EXT_5V.
    TEST_ASSERT_TRUE(has(want(caps(Cap::Ir)), Cap::Ext5V));
}

void test_gps_brings_the_rail_up_too(void) {
    // The GPS unit's red wire is the EXT_5V rail, like every PORT.A module.
    TEST_ASSERT_TRUE(has(want(caps(Cap::Gps)), Cap::Ext5V));
}

void test_nothing_else_asks_for_the_rail(void) {
    TEST_ASSERT_FALSE(has(want(caps(Cap::Display)), Cap::Ext5V));
    TEST_ASSERT_FALSE(has(want(caps(Cap::Imu)), Cap::Ext5V));
    TEST_ASSERT_FALSE(has(want(Cap::Mic | Cap::WiFi), Cap::Ext5V));
    TEST_ASSERT_FALSE(has(want(caps(Cap::RfPack)), Cap::Ext5V));
}

// -----------------------------------------------------------------------------
//  What cannot be on at the same time as what
// -----------------------------------------------------------------------------
void test_listening_wins_over_playing(void) {
    // Mic and speaker share BCLK, WS and MCLK, and the codec's two callbacks
    // set up the clock manager in conflicting ways. The mic keeps the bus.
    const CapMask m = want(Cap::Mic | Cap::Speaker);
    TEST_ASSERT_TRUE(has(m, Cap::Mic));
    TEST_ASSERT_FALSE(has(m, Cap::Speaker));
}

void test_infrared_silences_the_speaker(void) {
    // The receiver reads nothing while the amplifier is powered.
    const CapMask m = want(Cap::Ir | Cap::Speaker);
    TEST_ASSERT_TRUE(has(m, Cap::Ir));
    TEST_ASSERT_FALSE(has(m, Cap::Speaker));
}

void test_infrared_and_the_microphone_coexist(void) {
    const CapMask m = want(Cap::Ir | Cap::Mic);
    TEST_ASSERT_TRUE(has(m, Cap::Ir));
    TEST_ASSERT_TRUE(has(m, Cap::Mic));
}

void test_wifi_takes_the_front_end_from_bluetooth(void) {
    // WiFi and BLE share one 2.4 GHz front end. Running both time-slices it and
    // halves each one's rate.
    const CapMask m = want(Cap::WiFi | Cap::Ble);
    TEST_ASSERT_TRUE(has(m, Cap::WiFi));
    TEST_ASSERT_FALSE(has(m, Cap::Ble));
}

void test_gps_takes_the_port_wires_from_i2c(void) {
    // The UART and the I2C bus are the same two wires, G9 and G10.
    const CapMask m = want(Cap::Gps | Cap::PortA);
    TEST_ASSERT_TRUE(has(m, Cap::Gps));
    TEST_ASSERT_FALSE(has(m, Cap::PortA));
    TEST_ASSERT_TRUE(has(m, Cap::Ext5V));
}

void test_bluetooth_alone_is_left_alone(void) {
    TEST_ASSERT_TRUE(has(want(caps(Cap::Ble)), Cap::Ble));
}

// -----------------------------------------------------------------------------
//  Library mode
// -----------------------------------------------------------------------------
void test_library_mode_outranks_whatever_an_app_asked_for(void) {
    // Library mode is a device-wide setting. It removes the speaker from every
    // request, whatever the app asked for.
    TEST_ASSERT_FALSE(
        has(expandImplied(caps(Cap::Speaker), kLibraryOn), Cap::Speaker));
    TEST_ASSERT_TRUE(
        has(expandImplied(caps(Cap::Speaker), kLibraryOff), Cap::Speaker));
}

void test_library_mode_silences_nothing_but_the_speaker(void) {
    const CapMask m = expandImplied(Cap::Speaker | Cap::Mic | Cap::Display,
                                    kLibraryOn);
    TEST_ASSERT_TRUE(has(m, Cap::Mic));
    TEST_ASSERT_TRUE(has(m, Cap::Display));
    TEST_ASSERT_FALSE(has(m, Cap::Speaker));
}

// -----------------------------------------------------------------------------
//  Properties of the whole rule set
// -----------------------------------------------------------------------------
void test_a_request_with_nothing_hostile_in_it_is_left_alone(void) {
    const CapMask asked = Cap::Display | Cap::Imu;
    TEST_ASSERT_EQUAL_UINT32(asked, want(asked));
}

void test_asking_for_nothing_gets_nothing(void) {
    TEST_ASSERT_EQUAL_UINT32(0u, want(0u));
}

void test_expanding_an_expanded_mask_changes_nothing(void) {
    // The hub compares the expanded mask with the active one, so a second pass
    // must leave every mask unchanged.
    for (uint32_t bits = 0; bits < kEveryRequest; ++bits) {
        for (bool lib : {false, true}) {
            const CapMask once  = expandImplied(bits, lib);
            const CapMask twice = expandImplied(once, lib);
            TEST_ASSERT_EQUAL_UINT32(once, twice);
        }
    }
}

void test_the_speaker_never_survives_anything_that_beats_it(void) {
    // Library mode, the mic and infrared each remove the speaker, whatever else
    // the request holds.
    for (uint32_t bits = 0; bits < kEveryRequest; ++bits) {
        const CapMask asked = bits | caps(Cap::Speaker);
        for (bool lib : {false, true}) {
            const CapMask m = expandImplied(asked, lib);
            const bool beaten =
                lib || has(asked, Cap::Mic) || has(asked, Cap::Ir);
            TEST_ASSERT_EQUAL(!beaten, has(m, Cap::Speaker));
        }
    }
}

// -----------------------------------------------------------------------------
int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_the_port_brings_the_rail_up_too);
    RUN_TEST(test_infrared_brings_the_rail_up_too);
    RUN_TEST(test_gps_brings_the_rail_up_too);
    RUN_TEST(test_nothing_else_asks_for_the_rail);

    RUN_TEST(test_listening_wins_over_playing);
    RUN_TEST(test_infrared_silences_the_speaker);
    RUN_TEST(test_infrared_and_the_microphone_coexist);
    RUN_TEST(test_wifi_takes_the_front_end_from_bluetooth);
    RUN_TEST(test_gps_takes_the_port_wires_from_i2c);
    RUN_TEST(test_bluetooth_alone_is_left_alone);

    RUN_TEST(test_library_mode_outranks_whatever_an_app_asked_for);
    RUN_TEST(test_library_mode_silences_nothing_but_the_speaker);

    RUN_TEST(test_a_request_with_nothing_hostile_in_it_is_left_alone);
    RUN_TEST(test_asking_for_nothing_gets_nothing);
    RUN_TEST(test_expanding_an_expanded_mask_changes_nothing);
    RUN_TEST(test_the_speaker_never_survives_anything_that_beats_it);

    return UNITY_END();
}
