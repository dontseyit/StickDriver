// -----------------------------------------------------------------------------
//  Host tests for the spectrum maths.  pio test -e native
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cmath>
#include <vector>

#include "mathx/Spectrum.h"

using namespace sd;

namespace {
constexpr int   kN  = 1024;
constexpr float kFs = 16000.0f;
constexpr float kBinHz = kFs / kN;

/// Windowed FFT of a generated signal, returning the one-sided dB spectrum.
std::vector<float> spectrumOf(float freqHz, float amplitude) {
    std::vector<float> re(kN), im(kN, 0.0f), db(kN / 2);
    for (int i = 0; i < kN; ++i) {
        re[i] = amplitude * std::sin(2.0f * 3.14159265f * freqHz * i / kFs) *
                hannWindow(i, kN);
    }
    fftRadix2(re.data(), im.data(), kN);
    magnitudeDb(re.data(), im.data(), kN, db.data());
    return db;
}
}  // namespace

// -----------------------------------------------------------------------------
void test_fft_of_an_impulse_is_flat() {
    std::vector<float> re(kN, 0.0f), im(kN, 0.0f);
    re[0] = 1.0f;
    fftRadix2(re.data(), im.data(), kN);
    for (int i = 0; i < kN; ++i) {
        const float m = std::sqrt(re[i] * re[i] + im[i] * im[i]);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(1e-4f, 1.0f, m, "impulse spectrum not flat");
    }
}

void test_fft_places_a_tone_in_the_right_bin() {
    // Exactly on bin 64 -> 1000 Hz at these parameters.
    const auto db = spectrumOf(64.0f * kBinHz, 1.0f);
    TEST_ASSERT_EQUAL_INT(64, peakBin(db.data(), kN / 2, 1));
}

void test_fft_amplitude_is_corrected_for_the_window() {
    // A full-scale sine must read 0 dBFS once the Hann taper is undone.
    // Without the coherent-gain correction it reads about -6 dB.
    const auto db = spectrumOf(64.0f * kBinHz, 1.0f);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.5f, 0.0f, db[64], "amplitude not corrected");

    const auto half = spectrumOf(64.0f * kBinHz, 0.5f);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, -6.02f, half[64]);
}

void test_bin_amplitude_reads_back_in_the_units_that_went_in() {
    // 40 mg of shaking at 43.75 Hz must come back as 40 mg. The tone sits
    // exactly on a bin, so the test checks the scale factor alone. A tone
    // between bins loses up to 1.4 dB to scalloping.
    constexpr int   n   = 256;
    constexpr float fs  = 400.0f;   // the accelerometer's raised rate
    constexpr float amp = 0.040f;   // g
    constexpr int   bin = 28;
    const float     hz  = bin * fs / n;

    std::vector<float> re(n), im(n, 0.0f);
    for (int i = 0; i < n; ++i)
        re[i] = amp * std::sin(2.0f * 3.14159265f * hz * i / fs) * hannWindow(i, n);
    fftRadix2(re.data(), im.data(), n);

    int   peak = 0;
    float best = 0.0f;
    for (int k = 2; k < n / 2; ++k) {
        const float m = std::sqrt(re[k] * re[k] + im[k] * im[k]);
        if (m > best) { best = m; peak = k; }
    }
    TEST_ASSERT_EQUAL_INT(bin, peak);
    TEST_ASSERT_FLOAT_WITHIN(0.0005f, amp, best * hannAmplitudeScale(n));
}

void test_peak_frequency_interpolates_between_bins() {
    // The tone sits between bins. Without interpolation the answer snaps to a
    // multiple of 15.6 Hz.
    for (float f : {247.0f, 1013.0f, 2500.0f, 3777.0f}) {
        const auto  db  = spectrumOf(f, 1.0f);
        const float est = peakFrequency(db.data(), kN / 2, 2, kBinHz);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2.0f, f, est, "peak frequency off by >2 Hz");
    }
}

void test_peak_frequency_beats_raw_bin_resolution() {
    // The worst case for a bin readout is a tone halfway between two bins.
    const float f   = (64.5f) * kBinHz;
    const auto  db  = spectrumOf(f, 1.0f);
    const float raw = peakBin(db.data(), kN / 2, 2) * kBinHz;
    const float est = peakFrequency(db.data(), kN / 2, 2, kBinHz);
    TEST_ASSERT_TRUE_MESSAGE(std::fabs(est - f) < std::fabs(raw - f) * 0.5f,
                             "interpolation no better than the raw bin");
}

// -----------------------------------------------------------------------------
void test_a_weighting_matches_the_standard_table() {
    // IEC 61672 nominal values at the octave centres.
    struct Point { float hz, db; };
    const Point table[] = {
        { 31.5f, -39.4f}, {  63.0f, -26.2f}, { 125.0f, -16.1f},
        {250.0f,  -8.6f}, { 500.0f,  -3.2f}, {1000.0f,   0.0f},
        {2000.0f,  1.2f}, {4000.0f,   1.0f}, {8000.0f,  -1.1f},
    };
    for (const auto& p : table) {
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.4f, p.db, aWeightingDb(p.hz),
                                         "A-weighting off the standard curve");
    }
}

void test_a_weighting_is_exactly_zero_at_one_kilohertz() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, aWeightingDb(1000.0f));
}

void test_a_weighting_rolls_off_the_bottom_end() {
    // A rumbling room reads far quieter in dBA than in dBZ.
    TEST_ASSERT_TRUE(aWeightingDb(20.0f) < -45.0f);
    TEST_ASSERT_TRUE(aWeightingDb(50.0f) < -28.0f);
}

// -----------------------------------------------------------------------------
void test_a_weight_correction_is_window_independent() {
    // The correction is a ratio of two spectral sums. Scaling the whole
    // spectrum, as a different window or gain does, must leave it unchanged.
    std::vector<float> a(kN / 2), b(kN / 2);
    for (int i = 0; i < kN / 2; ++i) {
        a[i] = -40.0f + 10.0f * std::sin(i * 0.05f);
        b[i] = a[i] + 12.0f;   // 12 dB louder everywhere
    }
    const float ca = aWeightCorrectionDb(a.data(), kN / 2, 2, kBinHz);
    const float cb = aWeightCorrectionDb(b.data(), kN / 2, 2, kBinHz);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.01f, ca, cb, "correction moved with level");
}

void test_a_weight_correction_follows_the_spectrum_shape() {
    std::vector<float> low(kN / 2, -120.0f), mid(kN / 2, -120.0f);
    low[6]  = -20.0f;   // ~94 Hz
    mid[64] = -20.0f;   // 1 kHz
    // A-weighting barely touches 1 kHz but cuts the bottom end hard.
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, aWeightCorrectionDb(mid.data(), kN / 2, 2, kBinHz));
    TEST_ASSERT_TRUE_MESSAGE(aWeightCorrectionDb(low.data(), kN / 2, 2, kBinHz) < -15.0f,
                             "low-frequency content should be heavily weighted down");
}

// A full-scale negative sample is the one that proves a capture clipped.
void test_the_peak_counts_the_negative_rail() {
    const int16_t frame[] = {1000, INT16_MIN, INT16_MAX, -5};
    TEST_ASSERT_EQUAL_INT(32768, peakAbs(frame, 4));
}

// -----------------------------------------------------------------------------
void setUp() {}
void tearDown() {}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_fft_of_an_impulse_is_flat);
    RUN_TEST(test_fft_places_a_tone_in_the_right_bin);
    RUN_TEST(test_fft_amplitude_is_corrected_for_the_window);
    RUN_TEST(test_bin_amplitude_reads_back_in_the_units_that_went_in);
    RUN_TEST(test_peak_frequency_interpolates_between_bins);
    RUN_TEST(test_peak_frequency_beats_raw_bin_resolution);
    RUN_TEST(test_a_weighting_matches_the_standard_table);
    RUN_TEST(test_a_weighting_is_exactly_zero_at_one_kilohertz);
    RUN_TEST(test_a_weighting_rolls_off_the_bottom_end);
    RUN_TEST(test_a_weight_correction_is_window_independent);
    RUN_TEST(test_a_weight_correction_follows_the_spectrum_shape);
    RUN_TEST(test_the_peak_counts_the_negative_rail);
    return UNITY_END();
}
