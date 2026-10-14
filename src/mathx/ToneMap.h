#pragma once
// -----------------------------------------------------------------------------
//  ToneMap - turning an angle into a sound you can work by.
//
//  Audio feedback lets you watch the workpiece instead of the screen, so the
//  sound carries the whole measurement on three channels that do not interfere:
//
//    pitch   how close to target      rises as the error shrinks
//    rate    how close to target      pulses quicken, then fuse into a
//                                     continuous tone once inside tolerance
//    rhythm  which way you are out    one beep vs two, when a signed axis is
//                                     being tracked
//
//  The mapping is logarithmic in the error, which matters more than anything
//  else here. A linear map spends almost all its pitch range on the first
//  degree and leaves nothing for the last tenth, which is the part you are
//  listening to. On a log map every halving of the error is the same audible
//  step, so nulling from 5 deg to 0.05 deg feels identical at every scale.
//
//  Hardware-free: no Arduino, no M5. Unit-tested on the host.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

struct ToneCue {
    float    frequency  = 0.0f;  ///< Hz; 0 means silence
    uint16_t onMs       = 0;     ///< length of one beep
    uint16_t gapMs      = 0;     ///< spacing between the beeps of a pair
    uint16_t periodMs   = 0;     ///< pattern repeat
    uint8_t  pulses     = 1;     ///< 1 or 2, carries the sign
    bool     continuous = false; ///< inside tolerance: one unbroken tone
    bool     onTarget   = false;
    float    progress   = 0.0f;  ///< 0 at full scale, 1 at tolerance

    bool silent() const { return frequency <= 0.0f; }
};

struct ToneMapConfig {
    float    rangeDeg     = 5.0f;    ///< error at which the tone bottoms out
    float    toleranceDeg = 0.10f;   ///< error at which it goes continuous
    // The band is bounded below by the speaker and above by the ear.
    //
    // Below: the StickS3 driver is a 2011 cavity speaker with very little
    // output under about 1 kHz, having no cone excursion and no enclosure
    // volume. Asked for 220 Hz it gives not a quiet 220 Hz but the distortion
    // and rattle of a driver attempting a note it cannot reproduce. M5Stack's
    // own speaker example uses 4 kHz and 7 kHz for that reason.
    //
    // Above: hearing peaks around 3-4 kHz where the ear canal resonates, so a
    // tone up there is fatiguing out of proportion to its level, and this one
    // is held continuously while you work. Topping out at 2.6 kHz stays clear
    // of that peak and inside the driver's efficient range.
    //
    // The cost is pitch range: 1.4 octaves over the mapping's 5.6 halvings is
    // about 2.9 semitones per halving of the error. Still nearly a minor third,
    // and worth trading for a tone you can listen to for an hour.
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

    /// 0 at or beyond full scale, rising to 1 at the tolerance boundary.
    /// Logarithmic, so equal ratios of error give equal steps.
    float progress(float absDeg) const;

    /// `directional` encodes the sign as one beep (positive) or two (negative).
    /// Pass false for an inherently unsigned quantity such as total tilt.
    ///
    /// Stateful, because the tolerance boundary needs hysteresis: pulses and
    /// the continuous tone are different playback modes, so a reading hovering
    /// on the edge would tear the output down and rebuild it at tick rate.
    ToneCue map(float signedDeg, bool directional);

    bool onTarget() const { return _onTarget; }

private:
    ToneMapConfig _c{};
    bool          _onTarget = false;
};

// -----------------------------------------------------------------------------
//  ToneScheduler
//
//  Turns a cue into timed calls to the speaker. Separate from the mapping so
//  both can be tested without a speaker, and so the retrigger rules live in one
//  place: a continuous tone must NOT be restarted every frame or it clicks, but
//  it does have to follow the pitch as the error changes.
// -----------------------------------------------------------------------------
class ToneScheduler {
public:
    struct Action {
        bool     play       = false;  ///< start this tone, replacing any current one
        bool     stop       = false;  ///< go silent
        bool     continuous = false;  ///< hold indefinitely rather than beep once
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
