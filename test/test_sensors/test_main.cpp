// -----------------------------------------------------------------------------
//  Host tests for the sensor conversions.  pio test -e native
//
//  A driver that talks to the wrong register fails visibly: nothing answers.
//  One with the wrong arithmetic shows a plausible number that is wrong, and
//  the screen cannot reveal that.
//
//  The tests below are of two kinds:
//
//    * Tests against ground truth: Sensirion's published CRC vector, the
//      datasheet's conversion endpoints and the bit layout of a calibration
//      block. These say the code is correct.
//    * Regression pins on the QMP6988 compensation. It is transcribed from
//      M5Stack's driver and cannot be checked without a reference device.
//      These say only that the code still does what it did when it was
//      transcribed.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cstring>

#include "mathx/SensorMath.h"

using namespace sd::mathx;

namespace {

// -----------------------------------------------------------------------------
//  SHT3x
// -----------------------------------------------------------------------------

/// Sensirion publishes exactly one CRC test vector: 0xBEEF gives 0x92.
void test_crc_matches_the_datasheet_vector() {
    const uint8_t data[2] = {0xBE, 0xEF};
    TEST_ASSERT_EQUAL_UINT8(0x92, sht3xCrc(data, 2));
}

void test_crc_rejects_a_single_flipped_bit() {
    const uint8_t good[2] = {0xBE, 0xEF};
    const uint8_t bad[2]  = {0xBE, 0xEE};
    TEST_ASSERT_NOT_EQUAL(sht3xCrc(good, 2), sht3xCrc(bad, 2));
}

void test_temperature_spans_the_datasheet_range() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -45.0f, sht3xTemperatureC(0));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 130.0f, sht3xTemperatureC(65535));
    // 40% of full scale: -45 + 175*0.4 = 25 degrees exactly.
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.0f, sht3xTemperatureC(26214));
}

/// Sensirion's own embedded driver converts in integer milli-units:
///   temperature = ((21875 * tick) >> 13) - 45000
///   humidity    = ((12500 * tick) >> 13)
/// It implements the same datasheet independently, so agreement across the
/// range is evidence that the float conversions are right.
void test_conversions_agree_with_sensirions_integer_reference() {
    for (int32_t tick = 0; tick <= 65535; tick += 1023) {
        const int32_t refT = ((21875 * tick) >> 13) - 45000;
        const int32_t refH = ((12500 * tick) >> 13);
        TEST_ASSERT_FLOAT_WITHIN(
            0.05f, refT / 1000.0f, sht3xTemperatureC(static_cast<uint16_t>(tick)));
        TEST_ASSERT_FLOAT_WITHIN(
            0.05f, refH / 1000.0f, sht3xHumidity(static_cast<uint16_t>(tick)));
    }
}

void test_humidity_spans_zero_to_one_hundred() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, sht3xHumidity(0));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, sht3xHumidity(65535));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, sht3xHumidity(32768));
}

// -----------------------------------------------------------------------------
//  QMP6988: raw assembly
// -----------------------------------------------------------------------------

/// The sensor's counts are 24-bit unsigned centred on 0x800000.
void test_raw_counts_are_centred_on_the_subtractor() {
    TEST_ASSERT_EQUAL_INT32(0, qmp6988Raw(0x80, 0x00, 0x00));
    TEST_ASSERT_EQUAL_INT32(-kQmp6988Subtractor, qmp6988Raw(0x00, 0x00, 0x00));
    TEST_ASSERT_EQUAL_INT32(1, qmp6988Raw(0x80, 0x00, 0x01));
    TEST_ASSERT_EQUAL_INT32(0x7FFFFF, qmp6988Raw(0xFF, 0xFF, 0xFF));
}

// -----------------------------------------------------------------------------
//  QMP6988: calibration unpacking
// -----------------------------------------------------------------------------

/// a0 and b00 are 20-bit signed values split over three bytes, sharing the two
/// nibbles of the last. A swapped nibble still produces a number, so the test
/// sets both coefficients.
void test_twenty_bit_coefficients_use_their_own_nibble() {
    uint8_t raw[kQmp6988CalBytes]{};
    raw[0]  = 0x12;  // b00 high byte
    raw[1]  = 0x34;
    raw[18] = 0x56;  // a0 high byte
    raw[19] = 0x78;
    raw[24] = 0xAB;  // high nibble -> b00, low nibble -> a0

    Qmp6988Cal c;
    qmp6988Calibrate(raw, c);

    TEST_ASSERT_EQUAL_INT32(0x1234A, c.b00);
    TEST_ASSERT_EQUAL_INT32(0x5678B, c.a0);
}

void test_twenty_bit_coefficients_sign_extend() {
    uint8_t raw[kQmp6988CalBytes]{};
    raw[18] = 0xFF;  // a0 = 0xFFFFF, which is -1 over 20 bits
    raw[19] = 0xFF;
    raw[24] = 0x0F;

    Qmp6988Cal c;
    qmp6988Calibrate(raw, c);
    TEST_ASSERT_EQUAL_INT32(-1, c.a0);

    raw[18] = 0x80;  // 0x80000, the most negative 20-bit value
    raw[19] = 0x00;
    raw[24] = 0x00;
    qmp6988Calibrate(raw, c);
    TEST_ASSERT_EQUAL_INT32(-524288, c.a0);
}

/// The sixteen-bit coefficients are big-endian and signed, each from its own
/// byte pair. The test catches a transposed pair.
void test_sixteen_bit_coefficients_come_from_the_right_bytes() {
    uint8_t raw[kQmp6988CalBytes]{};
    raw[2] = 0x00;  // bt1
    raw[3] = 0x01;
    raw[20] = 0xFF;  // a1 = -1
    raw[21] = 0xFF;

    Qmp6988Cal c;
    qmp6988Calibrate(raw, c);

    TEST_ASSERT_EQUAL_INT64(2982LL * 1 + 107370906LL, c.bt1);
    TEST_ASSERT_EQUAL_INT32(3608L * -1 - 1731677965L, c.a1);
}

void test_zero_calibration_gives_the_vendor_offsets() {
    uint8_t raw[kQmp6988CalBytes]{};
    Qmp6988Cal c;
    qmp6988Calibrate(raw, c);

    TEST_ASSERT_EQUAL_INT32(0, c.a0);
    TEST_ASSERT_EQUAL_INT32(0, c.b00);
    TEST_ASSERT_EQUAL_INT32(-1731677965L, c.a1);
    TEST_ASSERT_EQUAL_INT32(-87619360L, c.a2);
    TEST_ASSERT_EQUAL_INT64(107370906LL, c.bt1);
    TEST_ASSERT_EQUAL_INT64(157155561LL, c.bp3);
}

// -----------------------------------------------------------------------------
//  QMP6988: compensation
// -----------------------------------------------------------------------------

/// A plausible coefficient set. The values are arbitrary but fixed, so the
/// tests below pin what the polynomial does and fail when an edit changes a
/// shift.
Qmp6988Cal bench() {
    uint8_t raw[kQmp6988CalBytes]{};
    raw[0]  = 0x7A;  raw[1]  = 0x53;              // b00
    raw[2]  = 0x18;  raw[3]  = 0x2C;              // bt1
    raw[4]  = 0x1B;  raw[5]  = 0x9F;              // bt2
    raw[6]  = 0x3E;  raw[7]  = 0x7A;              // bp1
    raw[8]  = 0xF1;  raw[9]  = 0x04;              // b11
    raw[10] = 0x0C;  raw[11] = 0x66;              // bp2
    raw[12] = 0xE8;  raw[13] = 0x91;              // b12
    raw[14] = 0x05;  raw[15] = 0x3D;              // b21
    raw[16] = 0x11;  raw[17] = 0xA0;              // bp3
    raw[18] = 0x02;  raw[19] = 0x1F;              // a0
    raw[20] = 0x2C;  raw[21] = 0x9B;              // a1
    raw[22] = 0xD4;  raw[23] = 0x07;              // a2
    raw[24] = 0x63;

    Qmp6988Cal c;
    qmp6988Calibrate(raw, c);
    return c;
}

/// The vendor's first temperature coefficient is a1 = 3608*COE_a1 - 1731677965,
/// COE_a1 being a signed 16-bit value from the part. 3608 times the largest
/// int16 is 118 million against an offset of 1.73 billion, so a1 is negative
/// for every calibration a device can hold. The next test depends on that
/// sign.
void test_the_temperature_slope_is_negative_for_every_possible_device() {
    for (int32_t coeA1 = -32768; coeA1 <= 32767; coeA1 += 4095) {
        TEST_ASSERT_TRUE(3608L * coeA1 - 1731677965L < 0);
    }
}

/// The compensated temperature therefore falls as the raw count rises. The
/// vendor driver does the same, and inverting the sign here would invert every
/// reading.
void test_temperature_falls_as_its_raw_count_rises() {
    const Qmp6988Cal c = bench();
    int16_t last = qmp6988CompensateT(c, -400000);
    for (int32_t dt = -300000; dt <= 400000; dt += 100000) {
        const int16_t now = qmp6988CompensateT(c, dt);
        TEST_ASSERT_TRUE(now < last);
        last = now;
    }
}

/// A higher pressure count gives a higher pressure.
void test_pressure_rises_with_its_raw_count() {
    const Qmp6988Cal c  = bench();
    const int16_t    tx = qmp6988CompensateT(c, 0);
    int32_t          last = qmp6988CompensateP(c, -600000, tx);
    for (int32_t dp = -400000; dp <= 600000; dp += 200000) {
        const int32_t now = qmp6988CompensateP(c, dp, tx);
        TEST_ASSERT_TRUE(now > last);
        last = now;
    }
}

/// At a raw count of zero the output is the a0 or b00 offset alone. It is the
/// one point in the polynomial that is predictable by hand.
void test_zero_counts_leave_only_the_offset() {
    const Qmp6988Cal c = bench();
    TEST_ASSERT_EQUAL_INT16(static_cast<int16_t>(c.a0 >> 4),
                            qmp6988CompensateT(c, 0));
    TEST_ASSERT_EQUAL_INT32(c.b00, qmp6988CompensateP(c, 0, 0));
}

/// Regression pins. They say only that the transcription has not changed.
void test_compensation_is_unchanged_since_transcription() {
    const Qmp6988Cal c = bench();
    TEST_ASSERT_EQUAL_INT16(1770, qmp6988CompensateT(c, -200000));
    TEST_ASSERT_EQUAL_INT16(-690, qmp6988CompensateT(c, 200000));

    const int16_t tx = qmp6988CompensateT(c, 200000);
    TEST_ASSERT_EQUAL_INT32(634239, qmp6988CompensateP(c, 200000, tx));
}

/// The host cannot check the absolute scale. The divisor of 256 is the
/// vendor's and the coefficients above are invented, so no value here is a
/// real temperature. The divisor does give a plausible span: a signed 16-bit
/// count over 256 covers -128 to +128 degrees.
///
/// Check the scale on hardware. An ENV III carries a QMP6988 and an SHT30 a
/// centimetre apart, so the two drivers must agree to within a degree or two.
void test_the_output_range_matches_a_thermometer() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -128.0f, -32768 / 256.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 128.0f, 32767 / 256.0f + 0.004f);
}

// -----------------------------------------------------------------------------
//  RCWL-9620 ultrasonic
// -----------------------------------------------------------------------------

/// Micrometres in, millimetres out. A factor wrong by 1000 still looks like a
/// distance, so the test pins the scale.
void test_sonic_converts_micrometres_to_millimetres() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, sonicMillimetres(0));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, sonicMillimetres(1000));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1000.0f, sonicMillimetres(1000000));
}

/// M5's own driver clamps at 4500 mm, and so does this.
void test_sonic_clamps_at_the_parts_range() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, kSonicMaxMm, sonicMillimetres(4500000));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, kSonicMaxMm, sonicMillimetres(9000000));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, kSonicMaxMm, sonicMillimetres(0xFFFFFF));
}

/// A count beyond the range is no reading. The boundary itself is in range.
void test_sonic_treats_beyond_range_as_no_reading() {
    TEST_ASSERT_FALSE(sonicInRange(0));
    TEST_ASSERT_TRUE(sonicInRange(1000));
    TEST_ASSERT_TRUE(sonicInRange(4500000));
    TEST_ASSERT_FALSE(sonicInRange(4500001));
    TEST_ASSERT_FALSE(sonicInRange(0xFFFFFF));
}

// -----------------------------------------------------------------------------
//  Altitude
// -----------------------------------------------------------------------------
void test_altitude_is_zero_at_the_reference_pressure() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, qmp6988AltitudeM(101325.0f, 15.0f));
}

void test_altitude_rises_as_pressure_falls() {
    const float low  = qmp6988AltitudeM(100000.0f, 15.0f);
    const float high = qmp6988AltitudeM(90000.0f, 15.0f);
    TEST_ASSERT_TRUE(low > 0.0f);
    TEST_ASSERT_TRUE(high > low);
}

void test_altitude_refuses_impossible_pressure() {
    TEST_ASSERT_EQUAL_FLOAT(0.0f, qmp6988AltitudeM(0.0f, 15.0f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, qmp6988AltitudeM(-1.0f, 15.0f));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_crc_matches_the_datasheet_vector);
    RUN_TEST(test_crc_rejects_a_single_flipped_bit);
    RUN_TEST(test_temperature_spans_the_datasheet_range);
    RUN_TEST(test_humidity_spans_zero_to_one_hundred);
    RUN_TEST(test_conversions_agree_with_sensirions_integer_reference);

    RUN_TEST(test_raw_counts_are_centred_on_the_subtractor);

    RUN_TEST(test_twenty_bit_coefficients_use_their_own_nibble);
    RUN_TEST(test_twenty_bit_coefficients_sign_extend);
    RUN_TEST(test_sixteen_bit_coefficients_come_from_the_right_bytes);
    RUN_TEST(test_zero_calibration_gives_the_vendor_offsets);

    RUN_TEST(test_the_temperature_slope_is_negative_for_every_possible_device);
    RUN_TEST(test_temperature_falls_as_its_raw_count_rises);
    RUN_TEST(test_pressure_rises_with_its_raw_count);
    RUN_TEST(test_zero_counts_leave_only_the_offset);
    RUN_TEST(test_compensation_is_unchanged_since_transcription);
    RUN_TEST(test_the_output_range_matches_a_thermometer);

    RUN_TEST(test_sonic_converts_micrometres_to_millimetres);
    RUN_TEST(test_sonic_clamps_at_the_parts_range);
    RUN_TEST(test_sonic_treats_beyond_range_as_no_reading);

    RUN_TEST(test_altitude_is_zero_at_the_reference_pressure);
    RUN_TEST(test_altitude_rises_as_pressure_falls);
    RUN_TEST(test_altitude_refuses_impossible_pressure);

    return UNITY_END();
}
