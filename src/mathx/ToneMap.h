#pragma once
// -----------------------------------------------------------------------------
//  ToneMap: maps an angle error to audio feedback.
//
//  The user watches the workpiece instead of the screen, so the sound carries
//  the whole measurement on three independent channels:
//
//    pitch   how close to target      rises as the error shrinks
//    rate    how close to target      pulses quicken, then fuse into a
//                                     continuous tone once inside tolerance
//    rhythm  which way you are out    one beep vs two, when a signed axis is
//                                     being tracked
//
//  The mapping is logarithmic in the error. Every halving of the error is the
//  same audible step, so nulling from 5 deg to 0.05 deg sounds the same at
//  every scale. Keep it logarithmic. A linear map spends almost all its pitch
//  range on the first degree and leaves nothing for the last tenth.
//
//  The code uses no Arduino or M5 calls and is unit-tested on the host.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

struct ToneCue {
    float    frequency  = 0.0f;  ///< Hz; 0 means silence
    uint16_t onMs       = 0;     ///< length of one beep
    uint16_t gapMs      = 0;     ///< spacing between the beeps of a pair
    uint16_t periodMs   = 0;     ///< pattern repeat
    uint8_t  pulses     = 1;     ///< 1 or 2, carries the sign
    bool     continuous = false; ///< inside tolerance, one unbroken tone
    bool     onTarget   = false;
    float    progress   = 0.0f;  ///< 0 at full scale, 1 at tolerance

    bool silent() const { return frequency <= 0.0f; }
};

struct ToneMapConfig {
    float    rangeDeg     = 5.0f;    ///< full-scale error; the tone is at fMin
    float    toleranceDeg = 0.10f;   ///< error at which it goes continuous
    // The speaker sets the lower limit of the band and the ear sets the upper.
    //
    // The StickS3 driver is a 2011 cavity speaker with very little output below
    // about 1 kHz. At 220 Hz it produces distortion and rattle.
    //
    // Hearing peaks around 3-4 kHz, where the ear canal resonates, and a tone
    // there is fatiguing out of proportion to its level. The on-target tone
    // plays continuously, so the band tops out at 2.6 kHz. That is below the
    // peak and inside the driver's efficient range.
    //
    // 1.4 octaves over the mapping's 5.6 halvings gives about 2.9 semitones per
    // halving of the error, nearly a minor third.
    float    fMin         = 1000.0f;  ///< Hz at full scale
    float    fMax         = 2600.0f;  ///< Hz on target
    uint16_t slowPeriodMs = 900;      ///< pulse period at full scale
    uint16_t fastPeriodMs = 150;      ///< pulse period at tolerance
};

class ToneMap {
public:
    void configure(const ToneMapConfig& c) { _c = c; _onTarget = false; }
    const ToneMapConfig& config() const { return _c; }
    void reset() { _onTarget = false; }

    /// Returns 0 at or beyond full scale, rising to 1 at the tolerance
    /// boundary. The scale is logarithmic, so equal ratios of error give equal
    /// steps.
    float progress(float absDeg) const;

    /// Returns the cue for an error of `signedDeg`. `directional` encodes the
    /// sign as one beep (positive) or two (negative). Pass false for an
    /// unsigned quantity such as total tilt.
    ///
    /// The tolerance boundary has hysteresis, so map() keeps state. Pulses and
    /// the continuous tone are different playback modes. Without hysteresis, a
    /// reading on the edge would switch between them at tick rate.
    ToneCue map(float signedDeg, bool directional);

    bool onTarget() const { return _onTarget; }

private:
    ToneMapConfig _c{};
    bool          _onTarget = false;
};

// -----------------------------------------------------------------------------
//  ToneScheduler
//
//  Turns a cue into timed calls to the speaker and holds the retrigger rules.
//  A continuous tone must NOT restart every frame, or it clicks. It must still
//  follow the pitch as the error changes.
// -----------------------------------------------------------------------------
class ToneScheduler {
public:
    struct Action {
        bool     play       = false;  ///< start this tone, replacing any current one
        bool     stop       = false;  ///< go silent
        bool     continuous = false;  ///< hold until stopped; else one beep
        float    frequency  = 0.0f;
        uint32_t durationMs = 0;      ///< meaningless when `continuous`
    };

    void reset();
    Action update(const ToneCue& cue, uint32_t nowMs);

private:
    uint32_t _periodStart = 0;
    float    _lastFreq    = 0.0f;
    uint8_t  _slot        = 0;
    bool     _primed      = false;
    bool     _continuous  = false;
    bool     _sounding    = false;
};

}  // namespace sd
