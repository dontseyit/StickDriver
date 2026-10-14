#pragma once
// -----------------------------------------------------------------------------
//  Thermal: die temperatures, and how much the device heated itself.
//
//  The board has no air thermometer. The ESP32-S3 and the BMI270 each report
//  their own junction temperature. That is the air temperature plus the heat
//  the board dissipates.
//
//  This file makes no ambient estimate, and screens show the dies as dies. The
//  SoC and the BMI270 sit centimetres apart on one PCB and rise together, so
//  their difference does not measure self-heating. Idle, they settle around
//  70 C and 60 C, a self-heating of some FORTY degrees. That rise moves with
//  the backlight, CPU, radio and charger, so subtracting a model of it cannot
//  give the room temperature to within a degree.
//
//  The file keeps two measurements:
//
//  THE SELF-HEATING. Switched on after a spell in a drawer, every die reads the
//  room, because nothing has been dissipated yet. The climb from there to the
//  plateau is the board's own contribution, observed on every cold start. MOOD
//  uses it to tell warmth the device made from warmth it was given.
//
//  COLD READINGS. Self-heating only adds heat, so a die reading is an UPPER
//  bound on the room. A die at 5 C proves a cold room; a die at 65 C proves
//  nothing. The appraiser's cold rules rely on this bound, and its warm rules
//  are stated in die temperatures.
//
//  The code makes no hardware calls and is unit-tested on the host.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

enum class TempSource : uint8_t { Soc, Imu, Pmic, Count };
constexpr int kTempSourceCount = static_cast<int>(TempSource::Count);

const char* tempSourceName(TempSource s);
/// Returns the part name, for a screen with room to show it.
const char* tempSourcePart(TempSource s);

/// One set of die temperatures, in Celsius. A source that did not answer is
/// marked invalid in `ok`, because 0 is a real temperature.
struct ThermalReading {
    float c[kTempSourceCount]{};
    bool  ok[kTempSourceCount]{};

    void set(TempSource s, float celsius);

    int   valid() const;
    float coolest() const;
    float hottest() const;
    /// Returns the mean of the sources that answered. The dies rise together,
    /// and the mean averages out each part's independent error of a degree or
    /// two.
    float mean() const;
    /// Returns the hottest minus the coolest source. Only the screen uses it,
    /// to show a spread that suddenly widens.
    float spread() const;
};

// -- the overheat guard -------------------------------------------------------
//  The device has no cooling, and stopping is its only way to shed heat.
//  Normal use stays well below these limits. The guard is for a fault, a
//  charger working inside a closed bag, or a sun-facing dashboard.

/// The die temperature at which the guard fires. The S3 is rated to 105 C
/// junction and this board idles near 70, so 90 sits between the two.
constexpr float kOverheatC = 90.0f;

/// Consecutive over-limit readings, one a second, before the guard fires. A
/// board this hot cannot cool within three seconds, so a single high sample is
/// sensor noise.
constexpr uint8_t kOverheatSamples = 3;

/// Counts consecutive over-limit readings and returns true once `streak`
/// reaches kOverheatSamples. With `valid` false the streak is unchanged,
/// because a silent sensor does not show that the board has cooled.
bool overheatTrip(float hottestC, bool valid, float limitC, uint8_t& streak);

/// Watches the board go from cold to warm and measures its self-heating. See
/// the file header.
class ThermalModel {
public:
    /// The assumed rise of the dies above the room once warm, used until the
    /// device measures its own. The first cold start that runs long enough to
    /// level off replaces it.
    static constexpr float kDefaultPlateauC = 7.0f;

    /// The ceiling on the plateau, set to the forty degrees measured on this
    /// board plus half again. It guards against a corrupt stored value. On a
    /// possibly-cold session, riseC() also never exceeds the observed climb.
    static constexpr float kMaxPlateauC = 60.0f;

    /// Time constant of the warm-up. Keep it fixed. The answer depends mostly
    /// on the plateau, and fitting both from one noisy curve makes both
    /// unreliable.
    static constexpr float kWarmupTauSec = 240.0f;

    /// How far the dies must climb before a session counts as having started
    /// cold. A smaller climb could come from the room or a part-cooled board.
    static constexpr float kColdRiseC = 2.5f;

    /// How long a possibly-cold session has to show a cold start before it is
    /// treated as warm. A cold board rises five degrees within this time, so a
    /// board that has not risen was not cold.
    static constexpr uint32_t kColdVerdictSec = 300;

    /// The climb is over when it slows to kPlateauRateCPerMin (degrees per
    /// minute) after running at least kPlateauMinSec.
    static constexpr float    kPlateauRateCPerMin = 0.12f;
    static constexpr uint32_t kPlateauMinSec      = 600;

    /// The weight given to each newly measured plateau. Sessions differ in
    /// screen, radio and charger use, so one session only adjusts the value.
    static constexpr float kPlateauBlend = 0.35f;

    void reset();

    /// Call once at start-up. Pass `mayBeCold` false when the reset reason
    /// shows the board was already running (a panic, a watchdog, a reflash).
    /// The session then never counts as a cold start, whatever the dies read.
    void beginSession(bool mayBeCold);

    void update(const ThermalReading& r, float dt, uint32_t atSec);

    bool  known() const { return _have; }
    /// The mean die temperature of the parts that answered. Every other value
    /// here derives from it. It is a junction temperature only.
    float dieC() const { return _die; }
    /// The self-heating the model currently estimates is in dieC().
    float riseC() const;
    /// The most the dies have risen since the anchor. On a possibly-cold
    /// session it bounds riseC(), because the device cannot have heated itself
    /// more than the dies rose.
    float observedClimbC() const { return _maxClimb; }

    /// The current plateau, and whether it was measured or assumed.
    float plateauC() const { return _plateau; }
    bool  plateauLearned() const { return _learned; }
    void  setPlateau(float c, bool learned);

    /// Returns true when this session is confirmed to have started cold.
    bool anchored() const { return _anchored; }
    /// The die reading at the start of the session. On an anchored session it
    /// is the room temperature, the only time this device measures it directly.
    float anchorC() const { return _anchorC; }

private:
    void learnPlateau(uint32_t atSec);

    float _die     = 0.0f;
    float _rise    = 0.0f;
    float _plateau = kDefaultPlateauC;
    bool  _learned = false;
    bool  _have    = false;

    // -- this session --------------------------------------------------------
    bool     _mayBeCold  = true;
    bool     _anchored   = false;
    float    _anchorC    = 0.0f;
    float    _sinceAnchor = 0.0f;
    bool     _started    = false;

    /// Slow-moving copy of the die temperature. The plateau test reads it, so
    /// one noisy sample cannot end the climb.
    float _maxClimb  = 0.0f;
    float _slowDie   = 0.0f;
    float _ratePerMin = 0.0f;
    bool  _plateauDone = false;
};

}  // namespace sd
