#pragma once
// -----------------------------------------------------------------------------
//  ShockDetect: peak acceleration events, with a flag for a peak the sensor
//  could not measure.
//
//  M5Unified leaves the BMI270 at its power-on defaults, 100 Hz output and
//  +/-8 g full scale, and exposes no API to change either. Both limit a
//  reading:
//
//    Bandwidth  An impact shorter than ~10 ms falls between samples, so its
//               peak is under-read. Handling, drops and knocks last tens of
//               milliseconds and are caught. A hammer blow is not.
//
//    Range      Past 8 g on any axis the sensor is pinned, and the magnitude
//               computed from pinned axes is smaller than the true one.
//
//  Saturation is detected per axis and carried on the event. The display shows
//  ">= 8 g" for a clipped event and no number.
//
//  Free fall is tracked beside the peak. A dropped parcel reads near 0 g on the
//  way down and then spikes, and the event records that it fell.
//
//  Hardware-free; unit-tested on the host.
// -----------------------------------------------------------------------------
#include "mathx/Vec3.h"

#include <cstdint>

namespace sd {

struct ShockEvent {
    uint32_t atMs     = 0;      ///< ms since arming
    float    peakG    = 0.0f;   ///< peak |a|, in g
    uint16_t durMs    = 0;      ///< how long it stayed above the threshold
    bool     clipped  = false;  ///< sensor pinned: peakG is a lower bound
    bool     freeFall = false;  ///< free fall just before or during the event
};

class ShockDetector {
public:
    struct Config {
        float    thresholdG = 2.0f;   ///< |a| that starts an event
        float    clipG      = 7.80f;  ///< per-axis level treated as pinned
        float    freeFallG  = 0.35f;  ///< |a| below this counts as falling
        /// How long after a fall an impact still counts as part of that drop.
        /// A fall comes before its impact and reads near zero, far below the
        /// trigger. The detector therefore records it outside any event.
        uint32_t freeFallWindowMs = 2000;
        uint32_t holdoffMs  = 250;    ///< quiet time before a new event can start
        uint32_t maxDurMs   = 3000;   ///< force-close a stuck event
    };

    void configure(const Config& c) { _c = c; }
    const Config& config() const { return _c; }

    void reset();

    /// Feed every accelerometer sample. Returns true on the sample that
    /// completes an event, and fills `out`.
    bool update(const Vec3& accelG, uint32_t nowMs, ShockEvent& out);

    bool  inEvent() const     { return _inEvent; }
    /// Largest |a| seen since reset, whether or not it made an event.
    float peakSinceReset() const { return _peakAll; }
    bool  peakClipped() const    { return _peakAllClipped; }
    /// Live magnitude, for the bar on screen.
    float lastMagnitude() const  { return _lastMag; }

private:
    static bool isClipped(const Vec3& a, float clipG) {
        return std::fabs(a.x) >= clipG || std::fabs(a.y) >= clipG ||
               std::fabs(a.z) >= clipG;
    }

    Config   _c{};
    bool     _inEvent        = false;
    uint32_t _startMs        = 0;
    uint32_t _lastEndMs      = 0;
    float    _peak           = 0.0f;
    bool     _clipped        = false;
    bool     _freeFall       = false;
    float    _peakAll        = 0.0f;
    bool     _peakAllClipped = false;
    float    _lastMag        = 1.0f;
    uint32_t _freeFallAt     = 0;
    bool     _freeFallSeen   = false;
};

// -----------------------------------------------------------------------------
//  TiltWatch: the same sensor armed as an alarm.
//
//  It holds the attitude it was armed at. It trips when the device stays tilted
//  or jolted past a threshold for longer than a debounce. The debounce keeps a
//  passing lorry from setting the alarm off.
// -----------------------------------------------------------------------------
class TiltWatch {
public:
    struct Config {
        float    tiltDeg   = 8.0f;   ///< departure from the armed attitude
        float    shockG    = 1.4f;   ///< |a| that counts as being knocked
        uint32_t debounceMs = 250;   ///< sustained breach before tripping
    };

    void configure(const Config& c) { _c = c; }
    const Config& config() const { return _c; }

    void arm(const Vec3& gravity);
    void disarm();
    bool armed() const     { return _armed; }
    bool triggered() const { return _triggered; }

    /// Current departure from the armed attitude, in degrees.
    float deviationDeg() const { return _deviation; }

    /// Returns true on the sample that trips it. It then stays triggered until
    /// disarm() or arm().
    bool update(const Vec3& accelG, uint32_t nowMs);

private:
    Config   _c{};
    Vec3     _ref{0, 0, 1};
    float    _deviation  = 0.0f;
    uint32_t _breachedAt = 0;
    bool     _inBreach   = false;
    bool     _armed      = false;
    bool     _triggered  = false;
};

}  // namespace sd
