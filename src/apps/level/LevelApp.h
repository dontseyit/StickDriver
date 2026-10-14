#pragma once
// -----------------------------------------------------------------------------
//  LEVEL: digital level and protractor.
//
//    LEVEL       two-axis inclination against gravity, or a surface set by ZERO
//    PROTRACTOR  zero on one face, rotate to another, read the angle turned
//                through, plus the miter setting for a joint of that angle
//    ROTATION    the angle turned through, measured by the gyroscope
//
//  PROTRACTOR and ROTATION measure the same angle with different sensors, on
//  adjacent screens. PROTRACTOR reads gravity, so it is exact and does not
//  drift. It cannot see rotation about gravity and saturates at 180 deg.
//
//  ROTATION integrates the gyro rate, so it works about any axis and counts
//  signed turns without limit. Its error grows with time spent moving, and it
//  needs its own zero each session. The screen shows which sensor answers.
//
//  Accuracy comes from reversal calibration, flip calibration and settled
//  averaging, in that order. Reversal removes the instrument's own zero error,
//  including die-to-case misalignment that no sensor trim corrects. Flip
//  removes accelerometer bias and scale error. See src/mathx/Inclinometer.h
//  for the maths and its host-side tests.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "mathx/Capture.h"
#include "mathx/Filter.h"
#include "mathx/Inclinometer.h"
#include "mathx/Rotation.h"
#include "mathx/ToneMap.h"
#include "ui/Widgets.h"

namespace sd::level {

/// Persisted calibration. Bump kCalVersion when the layout changes; loadCal()
/// ignores a record whose magic or version does not match.
struct CalRecord {
    uint32_t magic;
    uint16_t version;
    uint16_t axesDone;
    float    bias[3];
    float    gain[3];
    float    zeroDeg[3];
};
constexpr uint32_t kCalMagic   = 0x5644'4C56;  // "VLDV"
constexpr uint16_t kCalVersion = 1;

/// How hard the reading is damped. The user picks a preset from the menu;
/// Heavy suits a still surface and Fast a live adjustment.
struct DampingPreset {
    const char* name;
    float       alphaSlow;     ///< smoothing at rest
    float       alphaFast;     ///< smoothing while genuinely moving
    float       deadbandG;     ///< the sensor's own noise amplitude
    float       stabilityDeg;  ///< peak-to-peak spread that counts as settled
    const char* detail;
};
extern const DampingPreset kDamping[3];

/// The in-app menu items, shared by LevelApp.cpp and LevelDraw.cpp.
enum MenuId : int {
    kMenuHold = 0,
    kMenuTone,
    kMenuToneSrc,
    kMenuDamping,
    kMenuRotAxis,
    kMenuReversal,
    kMenuFlip,
    kMenuRange,
    kMenuClear,
    kMenuCount,
};

inline constexpr const char* kToneName[4] = {"off", "low", "medium", "high"};
inline constexpr const char* kToneSrcName[3] = {"total tilt", "left-right (signed)",
                                                "up-down (signed)"};

/// Rotation axis choices, in the order RotAxis declares them.
inline constexpr const char* kRotAxisName[5] = {"auto", "vertical", "short axis",
                                                "long axis", "through screen"};

enum class Screen : uint8_t { Level, Protractor, Rotation, Menu, Wizard };
enum class Wizard : uint8_t { None, Reversal, FlipAxes };

/// One prompted pose in a calibration wizard.
struct WizStep {
    const char* prompt;
    const char* detail;
    int8_t      axis;   ///< body axis that must point up/down, -1 = any
    int8_t      sign;   ///< +1 up, -1 down, 0 = don't care
};

class LevelApp : public App {
public:
    void onStart() override;
    void onStop() override;
    bool onEvent(const InputEvent& ev) override;
    void onTick(uint32_t dtUs) override;

    void sampleImu();
    void onDraw(ui::Canvas& c) override;

    const char* hintA() const override;
    const char* hintB() const override;
    const char* badge() const override;
    uint16_t    badgeColour() const override;

private:
    // -- audio ---------------------------------------------------------------
    void  setTone(uint8_t idx);
    void  updateTone(uint32_t nowMs);
    /// Gets the value to sound and whether its sign matters. Returns false when
    /// nothing should sound.
    bool  toneSource(float& valueDeg, bool& directional) const;

    // -- tuning --------------------------------------------------------------
    void applyDamping();
    void updateMotion(float accelMagnitude);
    void updateReadouts(bool settled);

    // -- persistence ---------------------------------------------------------
    void loadCal();
    void saveCal();
    void clearCal();

    // -- wizard --------------------------------------------------------------
    void        beginWizard(Wizard kind);
    void        wizardAdvance();
    void        wizardFinish();
    int         wizardStepCount() const;
    const WizStep& wizardStep(int i) const;
    bool        poseMatches(const WizStep& s) const;

    // -- drawing (LevelDraw.cpp) --------------------------------------------
    void drawLevel(ui::Canvas& c);
    void drawProtractor(ui::Canvas& c);
    void drawRotation(ui::Canvas& c);
    void drawMenu(ui::Canvas& c);
    void drawWizard(ui::Canvas& c);
    void drawVial(ui::Canvas& c, int cx, int cy, int r, float across, float up);
    void drawToneMeter(ui::Canvas& c, int x, int y);
    void drawAngleArc(ui::Canvas& c, int x, int y, int w, int h, float deg);

    // -- state ---------------------------------------------------------------
    Inclinometer        _inc;
    Protractor          _prot;
    ReversalCalibration _rev;

    AdaptiveVec3Filter    _filter;
    StabilityDetector<64> _stability;
    SettledCapture        _capture;

    /// Quantised, hysteretic display values; measured ones stay full precision.
    SteadyReadout _rdA, _rdB, _rdTotal, _rdAngle;

    LevelReading     _reading{};
    ProtractorResult _protResult{};
    Vec3  _gravity{0, 0, 1};  ///< filtered, calibrated, unit
    float _accelMag  = 1.0f;  ///< de-noised |a|, g
    float _accelRef  = 1.0f;  ///< its slow baseline, so a scale error is absorbed
    bool  _magPrimed = false;
    bool  _movingFlag = false;

    /// True under enough linear acceleration that the gravity vector is wrong.
    bool moving() const { return _movingFlag; }

    // -- rotation (the gyroscope half) ---------------------------------------
    /// Opens ROTATION and starts measuring the gyro zero. The other screens
    /// never wait for a gyro zero.
    void enterRotation();

    GyroCal         _gyroCal;
    GyroCalibration _gyroZero{};
    RotationGauge   _gauge;
    RotAxis         _rotAxis   = RotAxis::Auto;
    bool            _rotCal    = false;  ///< measuring the gyro's own zero
    uint32_t        _lastImuUs = 0;

    Screen _screen   = Screen::Level;
    Screen _menuFrom = Screen::Level;
    bool   _hold     = false;
    bool   _dirty    = false;  ///< calibration changed and needs saving

    ToneMap       _toneMap;
    ToneScheduler _toneSched;
    ToneCue       _toneCue{};

    ui::ListMenu _menu;
    uint8_t      _vialRangeIdx = 0;
    uint8_t      _dampIdx      = 1;  // Normal
    uint8_t      _toneIdx      = 0;  // 0 = off, then low / medium / high
    uint8_t      _toneSrcIdx   = 0;  // 0 = total tilt, 1 = axis A, 2 = axis B

    Wizard _wizard      = Wizard::None;
    int    _wizardStep  = 0;
    Vec3   _wizCapture[6]{};
    char   _wizResult[40]{};

    static constexpr float kVialRanges[3] = {5.0f, 15.0f, 45.0f};
};

}  // namespace sd::level
