#pragma once
// -----------------------------------------------------------------------------
//  RoomBands: third-octave band levels from one FFT frame, and their
//  A-weighted sum.
//
//  CALIBRATION measures the microphone offset on these bands.
//
//  The file is hardware-free, and the host tests check it against known
//  signals.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

// -----------------------------------------------------------------------------
//  The band set
// -----------------------------------------------------------------------------

/// Number of bands, on the standard third-octave centres. The bottom is set by
/// the FFT: at 7.8 Hz bins the 100 Hz band is three bins wide. The top is set
/// by Nyquist: the 6.3 kHz band reaches 7.13 kHz, inside the 8 kHz the
/// microphone's 16 kHz rate allows.
constexpr int kRoomBands = 19;

/// The preferred centre frequencies, for printing. Band edges come from
/// roomBandExactHz(). See roomBandBins().
extern const float kRoomBandHz[kRoomBands];

/// Index of the 1 kHz band. The exact centres are counted from it.
constexpr int kRoomBand1kHz = 10;

/// The exact midband frequency of a band, which its edges are built from.
///
/// The printed centres are ANSI S1.11's preferred numbers, rounded for reading,
/// and they do not chain: 160 Hz is 1.28 times 125 Hz, and the exact ratio is
/// 2^(1/3). Use this function for any per-band quantity.
float roomBandExactHz(int band);

/// Points in the transform the bands are summed from. 2048 points at 16 kHz is
/// a 128 ms frame. The low end sets the size, because a shorter transform
/// cannot resolve a third-octave band there.
constexpr int kRoomFft = 2048;

/// The FFT bins one band is summed over, inclusive.
///
/// The bins partition: one band's last bin is the next band's first minus one,
/// so every bin from the first band to the last is in exactly one band. That
/// needs the exact midband frequencies, since the printed labels are rounded
/// and do not chain. A band narrower than a bin gets the single nearest bin.
struct BandBins {
    int first = 0;
    int last  = 0;
};
BandBins roomBandBins(int band, float binHz, int bins);

/// One frame's band levels in dBFS, where a full-scale sine reads 0.
///
/// The bins are summed in power and normalised by the window's noise power
/// gain. The coherent gain suits a tone and over-reads broadband noise by
/// 1.76 dB, and these bands measure broadband noise. Spectrum.h describes the
/// two gains.
///
/// `re` and `im` are the output of a Hann-windowed transform of `n` points, and
/// the scaling is that window's. `outDb` receives kRoomBands values.
void roomBandLevels(const float* re, const float* im, int n, float sampleHz,
                    float* outDb);

// -----------------------------------------------------------------------------
//  A-weighting, over the bands
// -----------------------------------------------------------------------------
/// The A-weight at a band's exact midband frequency, which the band is built
/// from. The weight at the printed label differs by up to 0.18 dB, at the
/// bottom of the range where the curve is steepest: the 160 Hz band sits at
/// 157.49 Hz.
float roomBandWeightDb(int band);

/// One frame's A-weighted level, summed in power across the bands.
///
/// `bandDb` is kRoomBands values as roomBandLevels() produces them: dBFS with a
/// full-scale sine at 0. The result is on the same scale. Add the microphone's
/// calibration offset to get a sound level.
float aWeightedBandSum(const float* bandDb);

}  // namespace sd
