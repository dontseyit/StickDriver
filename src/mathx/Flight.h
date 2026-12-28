#pragma once
// -----------------------------------------------------------------------------
//  Flight: the height of a throw, from its time in the air.
//
//  A device in free fall reads near zero g. The sensor and its case accelerate
//  together, so nothing pushes on the proof mass. The interval between release
//  and catch is therefore the flight time, and
//
//      h = g t^2 / 8
//
//  The flight is symmetric. Half the time goes up, so v0 = g t / 2 and
//  h = v0^2 / 2g. One second is 1.23 m and two seconds is 4.9 m.
//
//  The formula assumes a catch at the release height. A lower catch makes the
//  fall outlast the rise, so the result reads high. Released at the waist and
//  caught 30 cm below, a throw of 1.00 m reports 1.15 m.
//
//  Every reading in free fall is the same zero, so the sensor cannot see that
//  error and the screen states it. With release and catch level, the result is
//  good to about a centimetre.
//
//  Free fall counts as a throw only when a launch preceded it. For a drop the
//  formula would report a quarter of the drop height. A throw needs a stroke:
//  about two and a half g on top of gravity, to reach 4.4 m/s over 40 cm of
//  arm. A drop reads one g until it reads zero.
//
//  Spin limits the method. The sensor sits some r from the spin axis and reads
//  w^2 r through the fall. Here r is a centimetre or two and is not measured,
//  so the spin threshold is reasoned and not calibrated.
//
//  A tumble of a turn or two a second adds hundredths of a g. Past about seven
//  hundred degrees a second the term reaches the free-fall threshold, and the
//  fall goes undetected or is detected in pieces. The minimum duration
//  discards the pieces, so the failure gives no answer instead of a wrong one.
//  Peak spin is reported with every throw.
//
//  Hardware-free; unit-tested on the host.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

/// Standard gravity, in m/s^2.
constexpr float kGravityMs2 = 9.80665f;

/// Apogee above the release point, in metres, for a flight of `airUs`.
float throwHeightM(uint32_t airUs);

/// The flight time, in microseconds, that reaches `heightM`. Returns 0 for a
/// height of zero or less.
uint32_t throwAirUsFor(float heightM);

/// Why a fall did not become a throw. The app shows the reason, so a refused
/// drop does not look like a broken app.
enum class ThrowMiss : uint8_t {
    None,
    NoLaunch,   ///< free fall with no launch before it: a drop
    TooShort,   ///< thrown, but in the air for less than minAirUs
    TooLong,    ///< in the air for longer than maxAirUs
};

/// The message for a miss, or "" for None.
const char* throwMissName(ThrowMiss m);

struct Throw {
    float    heightM = 0.0f;
    uint32_t airUs   = 0;
    /// Peak |a| during the launch stroke, in g. It shows how hard the device
    /// was thrown, and that it was thrown.
    float launchG = 0.0f;
    /// Peak |a| just after the catch, in g. Soft hands read single figures,
    /// and a snatch reads twenty.
    float catchG = 0.0f;
    /// Peak |w| in flight, degrees per second.
    float spinDps = 0.0f;
    bool  valid   = false;
};

class FlightDetector {
public:
    struct Config {
        /// |a| below this is free fall. ShockDetect uses the same figure.
        float freeFallG = 0.35f;
        /// |a| above this ends the fall. It sits above freeFallG, so a device
        /// on the boundary does not chatter. It sits well below the several g
        /// of a catch, so the sample that crosses it marks the catch.
        float endG = 0.55f;

        /// |a| the launch stroke has to reach. A gentle lift and release is
        /// about 1.2 g, and a real throw is two to four.
        float launchG = 1.5f;
        /// The longest gap between the stroke and the start of the fall.
        uint32_t launchWindowUs = 400000;

        /// The shortest flight that counts. It rejects a knock or a nudge.
        /// 150 ms is 2.8 cm.
        uint32_t minAirUs = 150000;
        /// How long a fall with no launch must last before it is reported as a
        /// drop. A swing crosses the free-fall threshold for a few
        /// milliseconds at a time, and this keeps each one quiet.
        uint32_t dropCallUs = 100000;
        /// The longest flight that counts. Three seconds is 11 m.
        uint32_t maxAirUs = 3000000;

        /// How long the detector tracks the peak of the catch before it
        /// reports.
        uint32_t catchWindowUs = 120000;

        /// Peak spin above which the app flags the result. It sits well under
        /// the spin where the centripetal term reaches freeFallG, because the
        /// timing degrades before the detection fails.
        float spinWarnDps = 500.0f;
    };

    void          configure(const Config& c) { _c = c; }
    const Config& config() const { return _c; }

    void reset();

    /// Feed every sample: |a| in g, |w| in degrees per second, and the time in
    /// microseconds. Returns true on the sample that completes a throw. Times
    /// are compared as unsigned differences, so a micros() wrap is harmless.
    bool update(float accelG, float gyroDps, uint32_t atUs, Throw& out);

    bool airborne() const { return _phase == Phase::Falling; }
    /// How long the current flight has lasted, or 0 when not airborne.
    uint32_t airborneUs(uint32_t nowUs) const;

    /// True while a launch is recent enough for the next fall to count as a
    /// throw.
    bool armed(uint32_t nowUs) const;

    /// The latest |a|, in g. A screen can show it as proof of sampling.
    float lastG() const { return _lastG; }

    /// The last refused fall, and when. It stays until clearMiss(), so the
    /// caller shows it once and then clears it.
    ThrowMiss lastMiss() const { return _miss; }
    uint32_t  lastMissUs() const { return _missAtUs; }
    void      clearMiss() { _miss = ThrowMiss::None; }

private:
    enum class Phase : uint8_t { Waiting, Falling, Catching };

    Config _c{};
    Phase  _phase = Phase::Waiting;

    uint32_t _launchAtUs = 0;
    bool     _launchSeen = false;
    float    _launchG    = 0.0f;

    ThrowMiss _miss     = ThrowMiss::None;
    uint32_t  _missAtUs = 0;
    /// Where a fall with no launch began, and whether it has been reported.
    uint32_t _unarmedAtUs = 0;
    bool     _unarmedFall = false;
    bool     _unarmedTold = false;

    uint32_t _fellAtUs  = 0;
    uint32_t _caughtAtUs = 0;
    float    _spinDps   = 0.0f;
    float    _catchG    = 0.0f;
    float    _lastG     = 1.0f;
};

}  // namespace sd
