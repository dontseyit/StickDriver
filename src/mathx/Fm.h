#pragma once
// -----------------------------------------------------------------------------
//  Fm: two-operator FM synthesis, rendered a note at a time.
//
//  Two-operator FM sets the tone from three numbers. A modulator runs at a
//  ratio of the carrier frequency, an index sets how hard it modulates, and an
//  envelope sets the decay. An index near zero gives a sine; a high index gives
//  a bell or a metallic clang. A note renders in about a millisecond on this
//  device.
//
//  FM produces sidebands at the carrier plus and minus multiples of the
//  modulator. Carson's rule puts the occupied bandwidth near
//  2*(index + 1)*modulator. Output runs at 22050 Hz, so energy above 11025 Hz
//  folds back to a frequency unrelated to the note.
//
//  Aliasing at a low index sounds like extra brightness and is hard to catch by
//  ear. The index is therefore clamped per carrier, so low notes get a wide
//  index range and high notes almost none.
//
//  The code makes no hardware calls and is unit-tested on the host.
// -----------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

namespace sd {

/// The StickS3 I2S sample rate, set by M5Unified. Every function here must
/// use the same rate.
constexpr float kSynthSampleHz = 22050.0f;

/// Modulator frequency as a multiple of the carrier. 1:1 is harmonic and warm,
/// 0.5 is an octave down and hollow, 3.5 is inharmonic and bell-like.
constexpr int   kFmRatioCount = 3;
extern const float       kFmRatios[kFmRatioCount];
extern const char* const kFmRatioNames[kFmRatioCount];

/// Returns the largest modulation index that keeps the upper sideband below
/// Nyquist, by Carson's rule. Returns 0 when the carrier alone is too high.
float fmSafeIndex(float carrierHz, float ratio, float sampleHz = kSynthSampleHz);

/// Renders one note into `out` and returns the number of samples written.
///
/// The envelope decays exponentially from full scale, like a struck or plucked
/// source. `index` is clamped by fmSafeIndex() before use, so a caller cannot
/// request an aliasing index.
///
/// `amplitude` is 0..1 of full scale. The buffer must hold `capacity` samples.
/// Rendering stops when the decay ends or the buffer fills, whichever is first.
size_t fmRenderNote(int16_t* out, size_t capacity, float carrierHz, float ratio,
                    float index, float decaySec, float amplitude,
                    float sampleHz = kSynthSampleHz);

/// Returns the sample count a note of this length needs. Use it to size the
/// buffer.
constexpr size_t fmNoteSamples(float decaySec, float sampleHz = kSynthSampleHz) {
    return static_cast<size_t>(decaySec * sampleHz);
}

}  // namespace sd
