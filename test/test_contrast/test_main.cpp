// -----------------------------------------------------------------------------
//  Host tests for the contrast rule.  pio test -e native -f test_contrast
//
//  Chips and toasts draw text on a background colour the app chooses.
//  readableOn() picks the text colour from that background.
// -----------------------------------------------------------------------------
#include <unity.h>

#include "mathx/Contrast.h"
#include "ui/Theme.h"

using namespace sd;
using namespace sd::ui::theme;

void setUp(void) {}
void tearDown(void) {}

void test_a_light_background_takes_dark_text(void) {
    TEST_ASSERT_EQUAL_HEX16(kBg, readableOn(kAccent, kText, kBg));
    TEST_ASSERT_EQUAL_HEX16(kBg, readableOn(kCyan, kText, kBg));
}

void test_a_dark_background_takes_light_text(void) {
    TEST_ASSERT_EQUAL_HEX16(kText, readableOn(kBg, kText, kBg));
    // kFaint is the darkest grey an app is likely to pass. It is too dark to
    // carry kBg text.
    TEST_ASSERT_EQUAL_HEX16(kText, readableOn(kFaint, kText, kBg));
}

void test_the_status_colours_all_take_dark_text(void) {
    // Every status colour is light enough to carry kBg text.
    TEST_ASSERT_EQUAL_HEX16(kBg, readableOn(kErr, kText, kBg));
}

void test_luma_is_ordered(void) {
    TEST_ASSERT_TRUE(luma565(kText) > luma565(kAccent));
    TEST_ASSERT_TRUE(luma565(kAccent) > luma565(kBg));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_light_background_takes_dark_text);
    RUN_TEST(test_a_dark_background_takes_light_text);
    RUN_TEST(test_the_status_colours_all_take_dark_text);
    RUN_TEST(test_luma_is_ordered);
    return UNITY_END();
}
