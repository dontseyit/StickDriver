#include "mathx/Spectrum.h"

namespace sd {

namespace {
constexpr float kPi = 3.14159265358979f;
}

// -----------------------------------------------------------------------------
void fftRadix2(float* re, float* im, int n) {
    if (n < 2 || !re || !im) return;

    // Bit-reversal permutation.
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            const float tr = re[i]; re[i] = re[j]; re[j] = tr;
            const float ti = im[i]; im[i] = im[j]; im[j] = ti;
        }
    }

    for (int len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * kPi / static_cast<float>(len);
        const float wr  = std::cos(ang);
        const float wi  = std::sin(ang);
        for (int i = 0; i < n; i += len) {
            float cr = 1.0f, ci = 0.0f;
            for (int k = 0; k < len / 2; ++k) {
                const int a = i + k;
                const int b = a + len / 2;

                const float xr = re[b] * cr - im[b] * ci;
                const float xi = re[b] * ci + im[b] * cr;

                re[b] = re[a] - xr;
                im[b] = im[a] - xi;
                re[a] += xr;
                im[a] += xi;

                const float ncr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = ncr;
            }
        }
    }
}

// -----------------------------------------------------------------------------
void magnitudeDb(const float* re, const float* im, int n, float* magDb) {
    if (!re || !im || !magDb || n < 2) return;
    const int   bins  = n / 2;
    // 2/n turns the transform into an amplitude, and dividing by the window's
    // coherent gain undoes the taper. hannAmplitudeScale() is the one place
    // that computes this factor.
    const float scale = hannAmplitudeScale(n);

    for (int i = 0; i < bins; ++i) {
        const float m = std::sqrt(re[i] * re[i] + im[i] * im[i]) * scale;
        magDb[i] = (m > 1e-9f) ? 20.0f * std::log10(m) : -180.0f;
    }
}

// -----------------------------------------------------------------------------
float aWeightingDb(float hz) {
    if (hz < 1.0f) return -200.0f;
    const double f2 = static_cast<double>(hz) * hz;

    const double num = 12194.0 * 12194.0 * f2 * f2;
    const double den = (f2 + 20.6 * 20.6) *
                       std::sqrt((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) *
                       (f2 + 12194.0 * 12194.0);
    if (den <= 0.0) return -200.0f;

    // The +2.00 dB offset is part of the definition. It normalises the curve
    // to exactly 0 dB at 1 kHz.
    return static_cast<float>(20.0 * std::log10(num / den) + 2.00);
}

float aWeightCorrectionDb(const float* magDb, int bins, int firstBin, float binHz) {
    if (!magDb || bins <= 0) return 0.0f;
    if (firstBin < 1) firstBin = 1;

    double total = 0.0, weighted = 0.0;
    for (int i = firstBin; i < bins; ++i) {
        const double p = std::pow(10.0, static_cast<double>(magDb[i]) / 10.0);
        total += p;
        weighted += p * std::pow(10.0, aWeightingDb(i * binHz) / 10.0);
    }
    if (total <= 1e-30 || weighted <= 1e-30) return 0.0f;
    return static_cast<float>(10.0 * std::log10(weighted / total));
}

// -----------------------------------------------------------------------------
int peakBin(const float* magDb, int bins, int firstBin) {
    if (!magDb || bins <= 0) return 0;
    if (firstBin < 1) firstBin = 1;
    int   best = firstBin;
    float bestV = -1e9f;
    for (int i = firstBin; i < bins; ++i) {
        if (magDb[i] > bestV) { bestV = magDb[i]; best = i; }
    }
    return best;
}

float peakFrequency(const float* magDb, int bins, int firstBin, float binHz) {
    const int k = peakBin(magDb, bins, firstBin);
    if (k <= 0 || k >= bins - 1) return k * binHz;

    // Parabolic interpolation on the log magnitude. It is very nearly exact
    // for a Hann-windowed tone.
    const float a = magDb[k - 1];
    const float b = magDb[k];
    const float c = magDb[k + 1];
    const float denom = a - 2.0f * b + c;
    if (std::fabs(denom) < 1e-6f) return k * binHz;

    float delta = 0.5f * (a - c) / denom;
    if (delta > 0.5f) delta = 0.5f;
    if (delta < -0.5f) delta = -0.5f;
    return (static_cast<float>(k) + delta) * binHz;
}

int peakAbs(const int16_t* x, int n) {
    int peak = 0;
    for (int i = 0; i < n; ++i) {
        const int v = x[i];  // negated as int, where -INT16_MIN fits
        const int a = v < 0 ? -v : v;
        if (a > peak) peak = a;
    }
    return peak;
}

}  // namespace sd
