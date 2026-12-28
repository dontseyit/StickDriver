// -----------------------------------------------------------------------------
//  Host tests for RoomBands.  pio test -e native
//
//  The tests feed the band analysis signals whose level is known exactly. A
//  full-scale sine must read 0 dBFS, because an error there shifts every
//  printed level by a constant. The A-weighting must match the standard curve
//  at the bands' exact centres.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cmath>
#include <vector>

#include "mathx/RoomBands.h"
#include "mathx/Spectrum.h"

using namespace sd;

namespace {

constexpr float kFs = 16000.0f;
constexpr int   kN  = kRoomFft;

/// Deterministic noise in [-1, 1]; a fixed seed keeps the tests repeatable.
struct Noise {
    uint32_t s = 20250831;
    float operator()() {
        s = s * 1664525u + 1013904223u;
        return (static_cast<float>(s >> 8) / 8388608.0f) - 1.0f;
    }
};

/// One Hann-windowed transform of a time-domain frame, as the app takes it.
void frameLevels(const std::vector<float>& x, float* outDb) {
    std::vector<float> re(kN), im(kN, 0.0f);
    for (int i = 0; i < kN; ++i) re[i] = x[static_cast<size_t>(i)] * hannWindow(i, kN);
    fftRadix2(re.data(), im.data(), kN);
    roomBandLevels(re.data(), im.data(), kN, kFs, outDb);
}

std::vector<float> sine(float hz, float amplitude) {
    std::vector<float> x(static_cast<size_t>(kN));
    for (int i = 0; i < kN; ++i) {
        x[static_cast<size_t>(i)] =
            amplitude * std::sin(6.283185307f * hz * static_cast<float>(i) / kFs);
    }
    return x;
}

/// The band a frequency belongs to, for the tests that put a tone in one.
int bandOf(float hz) {
    for (int b = 0; b < kRoomBands; ++b) {
        if (std::fabs(kRoomBandHz[b] - hz) < 0.5f) return b;
    }
    return -1;
}

/// Band levels that are flat except for one band set to `db`.
void oneBand(float* out, int band, float db, float rest = -180.0f) {
    for (int b = 0; b < kRoomBands; ++b) out[b] = rest;
    out[band] = db;
}

}  // namespace

// -----------------------------------------------------------------------------
//  Band layout
// -----------------------------------------------------------------------------
void test_the_bands_partition_the_bins(void) {
    // Every bin between the first band's first and the last band's last
    // belongs to exactly one band. Edges derived from the printed centres break
    // this, and the bin on each boundary lands in two bands.
    const float binHz = kFs / kN;
    int         prevLast = -1;
    for (int b = 0; b < kRoomBands; ++b) {
        const BandBins bb = roomBandBins(b, binHz, kN / 2);
        TEST_ASSERT_TRUE_MESSAGE(bb.first >= 1, "DC must never be in a band");
        TEST_ASSERT_TRUE_MESSAGE(bb.last >= bb.first, "band must have a bin");
        TEST_ASSERT_TRUE_MESSAGE(bb.last < kN / 2, "band must be under Nyquist");
        if (prevLast >= 0) {
            TEST_ASSERT_EQUAL_INT_MESSAGE(prevLast + 1, bb.first,
                                          "bands must meet exactly");
        }
        prevLast = bb.last;
    }
}

void test_each_band_contains_its_own_centre(void) {
    const float binHz = kFs / kN;
    for (int b = 0; b < kRoomBands; ++b) {
        const BandBins bb     = roomBandBins(b, binHz, kN / 2);
        const int      centre = static_cast<int>(kRoomBandHz[b] / binHz + 0.5f);
        TEST_ASSERT_TRUE(centre >= bb.first && centre <= bb.last);
    }
}

// -----------------------------------------------------------------------------
//  Level calibration
// -----------------------------------------------------------------------------
void test_a_full_scale_sine_reads_zero_dbfs_in_its_own_band(void) {
    // An error here shifts every printed level by a constant, and the result
    // still looks plausible.
    float db[kRoomBands];
    frameLevels(sine(1000.0f, 1.0f), db);
    TEST_ASSERT_FLOAT_WITHIN(0.2f, 0.0f, db[bandOf(1000.0f)]);
}

void test_halving_the_amplitude_costs_six_decibels(void) {
    float full[kRoomBands], half[kRoomBands];
    frameLevels(sine(1000.0f, 1.0f), full);
    frameLevels(sine(1000.0f, 0.5f), half);
    const int b = bandOf(1000.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.1f, -6.02f, half[b] - full[b]);
}

void test_a_tone_stays_in_its_own_band(void) {
    float db[kRoomBands];
    frameLevels(sine(1000.0f, 1.0f), db);
    const int b = bandOf(1000.0f);
    TEST_ASSERT_TRUE(db[b] - db[b - 1] > 30.0f);
    TEST_ASSERT_TRUE(db[b] - db[b + 1] > 30.0f);
}

void test_white_noise_rises_one_decibel_per_third_octave(void) {
    // A third-octave band is 2^(1/3) times wider than the one below, so flat
    // noise puts 10*log10(2^(1/3)) = 1.0 dB more into each. A wrong bin mapping
    // shows up here and almost nowhere else.
    //
    // The frames are averaged in power. A band of a few bins is a chi-square
    // estimate with a couple of dB of scatter, and an average of its decibels
    // is biased as well as noisy.
    Noise  noise;
    double acc[kRoomBands] = {0.0};
    constexpr int kAvg = 400;
    for (int f = 0; f < kAvg; ++f) {
        std::vector<float> x(static_cast<size_t>(kN));
        for (int i = 0; i < kN; ++i) x[static_cast<size_t>(i)] = noise() * 0.1f;
        float db[kRoomBands];
        frameLevels(x, db);
        for (int b = 0; b < kRoomBands; ++b) acc[b] += std::pow(10.0, db[b] / 10.0);
    }
    // The lowest bands are three bins wide and quantise coarsely, so the slope
    // is checked where the bands hold enough of them.
    for (int b = 9; b < kRoomBands; ++b) {
        const double lo = 10.0 * std::log10(acc[b - 1] / kAvg);
        const double hi = 10.0 * std::log10(acc[b] / kAvg);
        TEST_ASSERT_FLOAT_WITHIN(0.35f, 1.003f, static_cast<float>(hi - lo));
    }
}

// -----------------------------------------------------------------------------
//  A-weighting
// -----------------------------------------------------------------------------
void test_the_weighting_is_zero_at_a_kilohertz(void) {
    // A-weighting is zero at 1 kHz by definition. An error here shifts every
    // printed level by a constant.
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.0f, roomBandWeightDb(kRoomBand1kHz));
}

void test_the_weighting_matches_the_published_curve(void) {
    // IEC 61672 table 3, at the nominal frequencies it is tabulated at. They
    // go to aWeightingDb() as frequencies, with no band index. The tolerance is
    // 0.15 dB, because published tables round the last digit differently. A
    // real error in the curve would be whole decibels.
    struct { float hz; float db; } kExpect[] = {
        {100.0f,  -19.1f}, {250.0f,  -8.6f}, {500.0f, -3.2f}, {1000.0f, 0.0f},
        {2000.0f,   1.2f}, {4000.0f,  1.0f}, {6300.0f, -0.1f},
    };
    for (auto& e : kExpect) {
        TEST_ASSERT_FLOAT_WITHIN(0.15f, e.db, aWeightingDb(e.hz));
    }
}

void test_a_band_is_weighted_at_its_centre_and_not_at_its_label(void) {
    // The printed centres are rounded, and the curve is steep at the bottom of
    // the range. The 160 Hz band sits at 157.49 Hz, and weighting at the label
    // costs nearly two tenths of a decibel. No output shows that error.
    const float label = aWeightingDb(kRoomBandHz[2]);          // 160.00 Hz
    const float exact = aWeightingDb(roomBandExactHz(2));      // 157.49 Hz
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, exact, roomBandWeightDb(2));
    TEST_ASSERT_TRUE(std::fabs(label - exact) > 0.15f);

    // Where the label is the exact centre the two agree. The preferred numbers
    // coincide with the exact ones every third band.
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, aWeightingDb(kRoomBandHz[kRoomBand1kHz]),
                             roomBandWeightDb(kRoomBand1kHz));
}

void test_a_band_at_a_kilohertz_passes_through_unweighted(void) {
    float bands[kRoomBands];
    oneBand(bands, kRoomBand1kHz, -40.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, -40.0f, aWeightedBandSum(bands));
}

void test_the_low_bands_are_pushed_down_where_the_ear_ignores_them(void) {
    float bands[kRoomBands];
    oneBand(bands, 0, -40.0f);   // 100 Hz
    // -19 dB of weighting on a -40 dB band.
    TEST_ASSERT_FLOAT_WITHIN(0.2f, -59.1f, aWeightedBandSum(bands));
}

void test_two_equal_bands_sum_in_power(void) {
    float bands[kRoomBands];
    for (int b = 0; b < kRoomBands; ++b) bands[b] = -180.0f;
    bands[kRoomBand1kHz]     = -40.0f;
    bands[kRoomBand1kHz + 1] = -40.0f;   // 1.25 kHz, weighted +0.6 dB
    // Doubling power is +3 dB, plus the second band's own small weight.
    const float got = aWeightedBandSum(bands);
    TEST_ASSERT_TRUE(got > -37.4f && got < -36.6f);
}

// -----------------------------------------------------------------------------
void setUp() {}
void tearDown() {}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_bands_partition_the_bins);
    RUN_TEST(test_each_band_contains_its_own_centre);
    RUN_TEST(test_a_full_scale_sine_reads_zero_dbfs_in_its_own_band);
    RUN_TEST(test_halving_the_amplitude_costs_six_decibels);
    RUN_TEST(test_a_tone_stays_in_its_own_band);
    RUN_TEST(test_white_noise_rises_one_decibel_per_third_octave);
    RUN_TEST(test_the_weighting_is_zero_at_a_kilohertz);
    RUN_TEST(test_the_weighting_matches_the_published_curve);
    RUN_TEST(test_a_band_is_weighted_at_its_centre_and_not_at_its_label);
    RUN_TEST(test_a_band_at_a_kilohertz_passes_through_unweighted);
    RUN_TEST(test_the_low_bands_are_pushed_down_where_the_ear_ignores_them);
    RUN_TEST(test_two_equal_bands_sum_in_power);
    return UNITY_END();
}
