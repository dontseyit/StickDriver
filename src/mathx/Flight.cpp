#include "mathx/Flight.h"

#include <cmath>

namespace sd {

// -----------------------------------------------------------------------------
const char* throwMissName(ThrowMiss m) {
    switch (m) {
        case ThrowMiss::NoLaunch: return "that was a drop, not a throw";
        case ThrowMiss::TooShort: return "too small to measure";
        case ThrowMiss::TooLong:  return "too long to be a catch";
        default:                  return "";
    }
}

float throwHeightM(uint32_t airUs) {
    const float t = static_cast<float>(airUs) * 1e-6f;
    return kGravityMs2 * t * t / 8.0f;
}

uint32_t throwAirUsFor(float heightM) {
    if (!(heightM > 0.0f)) return 0;
    const float t = std::sqrt(8.0f * heightM / kGravityMs2);
    return static_cast<uint32_t>(t * 1e6f + 0.5f);
}

// -----------------------------------------------------------------------------
/// Keeps the last miss. The rejection paths reset first and then record the
/// reason, so a refused flight leaves the same state as a completed one.
void FlightDetector::reset() {
    _phase      = Phase::Waiting;
    _launchAtUs = 0;
    _launchSeen = false;
    _launchG    = 0.0f;
    _unarmedAtUs = 0;
    _unarmedFall = false;
    _unarmedTold = false;
    _fellAtUs   = 0;
    _caughtAtUs = 0;
    _spinDps    = 0.0f;
    _catchG     = 0.0f;
    _lastG      = 1.0f;
}

uint32_t FlightDetector::airborneUs(uint32_t nowUs) const {
    return (_phase == Phase::Falling) ? (nowUs - _fellAtUs) : 0;
}

bool FlightDetector::armed(uint32_t nowUs) const {
    return _launchSeen && (nowUs - _launchAtUs) <= _c.launchWindowUs;
}

bool FlightDetector::update(float accelG, float gyroDps, uint32_t atUs,
                            Throw& out) {
    _lastG = accelG;

    switch (_phase) {
        case Phase::Waiting: {
            // Record the stroke as it happens. Once the device is weightless,
            // the evidence of the launch has passed.
            if (accelG >= _c.launchG) {
                // Start a new peak, unless this stroke is still in progress.
                if (!armed(atUs)) _launchG = 0.0f;
                if (accelG > _launchG) _launchG = accelG;
                _launchAtUs = atUs;
                _launchSeen = true;
            }
            if (accelG >= _c.freeFallG) {
                _unarmedFall = false;
                _unarmedTold = false;
                return false;
            }
            // Free fall with no stroke before it is a drop, and g t^2 / 8 does
            // not apply to a drop. Refuse it, and report it once the fall has
            // lasted dropCallUs.
            if (!armed(atUs)) {
                if (!_unarmedFall) {
                    _unarmedFall = true;
                    _unarmedAtUs = atUs;
                } else if (!_unarmedTold &&
                           (atUs - _unarmedAtUs) >= _c.dropCallUs) {
                    _unarmedTold = true;
                    _miss        = ThrowMiss::NoLaunch;
                    _missAtUs    = atUs;
                }
                return false;
            }
            _unarmedFall = false;
            _unarmedTold = false;

            _phase    = Phase::Falling;
            _fellAtUs = atUs;
            _spinDps  = gyroDps;
            return false;
        }

        case Phase::Falling: {
            if (gyroDps > _spinDps) _spinDps = gyroDps;

            if (accelG <= _c.endG) {
                // Still falling. Past maxAirUs the flight is refused.
                if ((atUs - _fellAtUs) > _c.maxAirUs) {
                    reset();
                    _miss     = ThrowMiss::TooLong;
                    _missAtUs = atUs;
                    // The device is still falling, and the Waiting case would
                    // report the rest as a drop. Mark the drop as reported, so
                    // one fall gives one miss.
                    _unarmedFall = true;
                    _unarmedTold = true;
                    _unarmedAtUs = atUs;
                }
                return false;
            }

            _phase      = Phase::Catching;
            _caughtAtUs = atUs;
            _catchG     = accelG;
            return false;
        }

        case Phase::Catching: {
            if (accelG > _catchG) _catchG = accelG;
            if ((atUs - _caughtAtUs) < _c.catchWindowUs) return false;

            const uint32_t air = _caughtAtUs - _fellAtUs;
            // Reset before the verdict, so a refused flight leaves the same
            // state as a completed one: waiting, with no stale launch to arm
            // the next fall.
            const float spin  = _spinDps;
            const float caught = _catchG;
            const float thrown = _launchG;
            reset();

            // Both refusals passed the launch gate, so the device was thrown.
            // The miss records which limit the flight broke.
            if (air < _c.minAirUs) {
                _miss     = ThrowMiss::TooShort;
                _missAtUs = atUs;
                return false;
            }
            if (air > _c.maxAirUs) {
                _miss     = ThrowMiss::TooLong;
                _missAtUs = atUs;
                return false;
            }

            out.airUs   = air;
            out.heightM = throwHeightM(air);
            out.launchG = thrown;
            out.catchG  = caught;
            out.spinDps = spin;
            out.valid   = true;
            return true;
        }
    }
    return false;
}

}  // namespace sd
