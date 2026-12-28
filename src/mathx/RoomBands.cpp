#include "mathx/RoomBands.h"

#include "mathx/Spectrum.h"

#include <cmath>

namespace sd {

const float kRoomBandHz[kRoomBands] = {
    100.0f,  125.0f,  160.0f,  200.0f,  250.0f,  315.0f,  400.0f,
    500.0f,  630.0f,  800.0f,  1000.0f, 1250.0f, 1600.0f, 2000.0f,
    2500.0f, 3150.0f, 4000.0f, 5000.0f, 6300.0f};

namespace {

/// Third-octave band edges: the centre divided and multiplied by 2^(1/6).
constexpr float kBandEdgeRatio = 1.122462f;

/// Mean of w[n]^2 for a Hann window. kHannCoherentGain is the mean of w[n].
/// The coherent gain suits a tone, and this gain suits noise.
constexpr float kHannNoisePowerGain = 0.375f;

/// Mean square of a full-scale sine. It is the 0 dBFS reference everywhere on
/// this device.
constexpr float kFullScaleMeanSquare = 0.5f;

/// A power sum below this is silence, and rounding dominates it.
constexpr double kTinyPower = 1e-12;

}  // namespace

// -----------------------------------------------------------------------------
float roomBandExactHz(int band) {
    return 1000.0f * std::pow(2.0f, static_cast<float>(band - kRoomBand1kHz) / 3.0f);
}

BandBins roomBandBins(int band, float binHz, int bins) {
    BandBins out;
    if (band < 0 || band >= kRoomBands || !(binHz > 0.0f) || bins <= 1) return out;

    const float centre = roomBandExactHz(band);
    const float lo     = centre / kBandEdgeRatio;
    const float hi     = centre * kBandEdgeRatio;

    // Use floor(lo)+1, not ceil(lo). One band's upper edge is the next band's
    // lower edge, so ceil(lo) puts a bin that lands exactly on the boundary
    // into both bands. With floor(lo)+1 the bins partition at any bin width.
    int first = static_cast<int>(std::floor(lo / binHz)) + 1;
    int last  = static_cast<int>(std::floor(hi / binHz));

    // Bin 0 is DC. It carries the microphone's own offset and no sound.
    if (first < 1) first = 1;
    if (last >= bins) last = bins - 1;
    // A band narrower than a bin takes the nearest bin, so it still
    // contributes.
    if (last < first) {
        first = static_cast<int>(centre / binHz + 0.5f);
        if (first < 1) first = 1;
        if (first >= bins) first = bins - 1;
        last = first;
    }
    out.first = first;
    out.last  = last;
    return out;
}

void roomBandLevels(const float* re, const float* im, int n, float sampleHz,
                    float* outDb) {
    if (!re || !im || !outDb || n < 4 || !(sampleHz > 0.0f)) return;

    const int   bins  = n / 2;
    const float fn    = static_cast<float>(n);
    const float binHz = sampleHz / fn;
    // Parseval, one-sided. Summing bin power gives N times the windowed frame's
    // energy, so dividing by N^2 and by the window's mean square recovers the
    // signal's own mean square. The 2 folds in the mirrored half.
    const float scale = 2.0f / (fn * fn * kHannNoisePowerGain);

    for (int b = 0; b < kRoomBands; ++b) {
        const BandBins bb = roomBandBins(b, binHz, bins);
        double         acc = 0.0;
        for (int i = bb.first; i <= bb.last; ++i) {
            acc += static_cast<double>(re[i]) * re[i] +
                   static_cast<double>(im[i]) * im[i];
        }
        const double ms = acc * static_cast<double>(scale) / kFullScaleMeanSquare;
        outDb[b] = (ms > 1e-18) ? static_cast<float>(10.0 * std::log10(ms)) : -180.0f;
    }
}

// -----------------------------------------------------------------------------
float roomBandWeightDb(int band) {
    if (band < 0 || band >= kRoomBands) return -200.0f;
    return aWeightingDb(roomBandExactHz(band));
}

float aWeightedBandSum(const float* bandDb) {
    if (!bandDb) return -180.0f;
    double p = 0.0;
    for (int b = 0; b < kRoomBands; ++b) {
        p += std::pow(10.0, (static_cast<double>(bandDb[b]) +
                             static_cast<double>(roomBandWeightDb(b))) / 10.0);
    }
    return (p > kTinyPower) ? static_cast<float>(10.0 * std::log10(p)) : -180.0f;
}

}  // namespace sd
