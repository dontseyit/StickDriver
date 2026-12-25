#pragma once
// -----------------------------------------------------------------------------
//  Spectrum: FFT, windowing and weighting.
//
//  The radix-2 FFT is about eighty lines and runs a 1024-point transform in
//  well under a millisecond on the S3's FPU. It is hardware-free, so the host
//  tests check it against known signals.
// -----------------------------------------------------------------------------
#include <cmath>
#include <cstdint>

namespace sd {

/// In-place radix-2 decimation-in-time complex FFT. `n` must be a power of two.
void fftRadix2(float* re, float* im, int n);

/// Hann window. An untapered frame smears a pure tone across the whole
/// spectrum and hides the frequency of a buzz.
inline float hannWindow(int i, int n) {
    return 0.5f * (1.0f - std::cos(6.283185307f * static_cast<float>(i) /
                                   static_cast<float>(n - 1)));
}

/// Coherent gain of the Hann window. A windowed frame is quieter than the
/// signal in it, and dividing by this gain restores the amplitude.
constexpr float kHannCoherentGain = 0.5f;

/// Scale from a Hann-windowed FFT bin magnitude to the peak amplitude of a
/// tone, in whatever units the samples were in.
///
/// Two over N turns a two-sided spectrum into a one-sided one; dividing by the
/// window's coherent gain undoes the taper. Get either wrong and every
/// amplitude the instrument prints is out by a fixed factor.
constexpr float hannAmplitudeScale(int n) {
    return 2.0f / (static_cast<float>(n) * kHannCoherentGain);
}

/// One-sided magnitude spectrum in dB relative to full scale.
/// `magDb` receives n/2 values. `re`/`im` are consumed in place by the caller's
/// FFT; this only reads them.
void magnitudeDb(const float* re, const float* im, int n, float* magDb);

/// IEC 61672 A-weighting, in dB, at a given frequency. It is zero at 1 kHz,
/// about -16 dB at 125 Hz and about -39 dB at 31.5 Hz. An unweighted reading
/// of a room full of rumble therefore reads louder than it sounds.
float aWeightingDb(float hz);

/// How much quieter a signal is once A-weighted, in dB.
///
/// The result is a ratio of two spectral sums, so every window and scaling
/// term cancels. The coherent-gain correction suits a tone's amplitude but
/// over-reads broadband noise by about 1.8 dB, because a Hann window's noise
/// bandwidth is 1.5 bins. Apply the ratio to a true time-domain RMS instead.
float aWeightCorrectionDb(const float* magDb, int bins, int firstBin, float binHz);

/// Index of the loudest bin, ignoring the first `firstBin` (DC and the lowest
/// bins are dominated by drift and wind noise).
int peakBin(const float* magDb, int bins, int firstBin);

/// Peak frequency with parabolic interpolation across the three bins around the
/// maximum. Without it the answer is quantised to the bin width, 15.6 Hz at
/// 1024 points and 16 kHz, far coarser than the peak can be located.
float peakFrequency(const float* magDb, int bins, int firstBin, float binHz);

/// Largest sample magnitude in `x`. A full-scale negative sample reads 32768,
/// which no `int16_t` holds.
int peakAbs(const int16_t* x, int n);

}  // namespace sd
