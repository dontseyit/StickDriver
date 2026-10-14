#include "apps/level/LevelApp.h"

#include "core/AppManager.h"
#include "core/Log.h"
#include "mathx/ScreenTilt.h"
#include "services/ServiceHub.h"
#include "services/Settings.h"

#include <cmath>

#include <cstdio>
#include <cstring>

namespace sd::level {

// Host tests against a simulated BMI270 (test_main.cpp) give these figures.
// "settle" is the time to within 1% of a 5 degree step. The other columns are
// the residual wander under zero-mean shake of that size.
//
//              settle    3 mg    20 mg     50 mg
//   Fast        1.3 s   0.001    0.007     0.259 deg
//   Normal      2.8 s   0.000    0.003     0.196 deg
//   Heavy       5.9 s   0.003    0.001     0.112 deg
//
// Wander climbs at 50 mg, where the disturbance crosses the knee. A surface
// that shaky cannot give a tenth of a degree, and the app shows MOVING. Keep
// each stability threshold above its preset's filtered noise floor. A tighter
// threshold never latches STABLE, and the display flicks between the sample
// and the window mean.
const DampingPreset kDamping[3] = {
    {"Fast",   0.015f, 0.30f, 0.004f, 0.12f, "1.3 s - chasing an adjustment"},
    {"Normal", 0.005f, 0.22f, 0.004f, 0.07f, "2.8 s - general use"},
    {"Heavy",  0.002f, 0.12f, 0.004f, 0.04f, "5.9 s - checking a still surface"},
};

namespace {

constexpr AppInfo kInfo{
    .id       = "level",
    .title    = "LEVEL",
    .subtitle = "inclinometer + protractor",
    .group    = "MEASURE",
    .order    = 60,
    .needs    = Cap::Display | Cap::Imu,
    .rotation = 1,     // landscape, for the width of the vial
    .tickHz   = 200,   // poll above the BMI270 output rate to miss no sample
    .drawHz   = 25,
    .accent   = ui::theme::kCyan,
    .what     = "Two-axis tilt, a protractor for the angle between two faces, and a gyro gauge for turns gravity cannot see.",
    .how      = "A zeros to the surface. B cycles the three screens.",
    .care     = "Run the reversal zero once from the menu. Two decimals are claimed only when STABLE lights.",
};

// ---- calibration wizards ----------------------------------------------------
// Reversal takes two poses on one surface, 180 deg apart. It removes the
// instrument's own error and needs no surface known to be level.
constexpr WizStep kReversalSteps[] = {
    {"PLACE ON SURFACE", "any flat surface, need not be level", -1, 0},
    {"ROTATE 180 DEG",   "same spot, same face, spun half turn", -1, 0},
};

// Flip takes six poses, one per axis direction. It removes bias and scale
// error.
constexpr WizStep kFlipSteps[] = {
    {"TOP EDGE UP",   "stand it on its bottom edge", 0, +1},
    {"TOP EDGE DOWN", "flip 180 deg",                0, -1},
    {"LEFT END UP",   "stand it on its right end",   1, +1},
    {"LEFT END DOWN", "flip 180 deg",                1, -1},
    {"SCREEN UP",   "lay it on its back",    2, +1},
    {"SCREEN DOWN", "flip 180 deg",          2, -1},
};

// Percent of the audio service's volume ceiling. The ceiling is already
// battery-safe.
constexpr uint8_t kToneVolume[4] = {0, 30, 60, 100};

constexpr uint32_t kCaptureSamples = 200;  // ~2 s at 100 Hz

}  // namespace

// -----------------------------------------------------------------------------
//  Lifecycle
// -----------------------------------------------------------------------------
void LevelApp::onStart() {
    _menu.setCount(kMenuCount);
    loadCal();          // brings in the saved damping, tone and range settings
    applyDamping();

    ToneMapConfig tc;
    tc.rangeDeg     = kVialRanges[_vialRangeIdx];
    tc.toleranceDeg = 0.10f;
    _toneMap.configure(tc);
    setTone(_toneIdx);

    _screen = Screen::Level;
    _hold   = false;
}

// -----------------------------------------------------------------------------
//  Audio guidance
// -----------------------------------------------------------------------------
void LevelApp::setTone(uint8_t idx) {
    _toneIdx = idx % 4;
    _toneSched.reset();
    _toneMap.reset();
    _toneCue = ToneCue{};
    services().audio().stop();

    if (_toneIdx == 0) {
        // Release the speaker. A silent amplifier still draws current from the
        // 250 mAh cell.
        apps().requestCaps(0);
        return;
    }
    apps().requestCaps(caps(Cap::Speaker));
    services().audio().setVolumePercent(kToneVolume[_toneIdx]);
}

bool LevelApp::toneSource(float& valueDeg, bool& directional) const {
    directional = false;

    // Stay silent on a held, moving or invalid reading. The user acts on the
    // tone without looking at the screen.
    if (_hold || moving() || !_reading.valid) return false;

    // Stay silent in the menu and wizard. The speaker shares a chassis with the
    // IMU, so a tone would shake the capture being averaged.
    if (_screen == Screen::Menu || _screen == Screen::Wizard) return false;

    if (_screen == Screen::Protractor) {
        // The value nears zero as the device returns to the reference, so the
        // user can transfer an angle by ear.
        if (!_protResult.valid) return false;
        valueDeg = _protResult.included;
        return true;
    }

    const ScreenTilt st = screenTilt(_reading.face, _reading.tiltA, _reading.tiltB);
    switch (_toneSrcIdx) {
        case 1: valueDeg = st.across; directional = true; break;
        case 2: valueDeg = st.up;     directional = true; break;
        default: valueDeg = _reading.total; break;
    }
    return true;
}

void LevelApp::updateTone(uint32_t nowMs) {
    if (_toneIdx == 0) return;

    float value = 0.0f;
    bool  directional = false;
    _toneCue = toneSource(value, directional) ? _toneMap.map(value, directional)
                                              : ToneCue{};

    const ToneScheduler::Action a = _toneSched.update(_toneCue, nowMs);
    if (a.play) {
        if (a.continuous) services().audio().hold(a.frequency);
        else              services().audio().beep(a.frequency, a.durationMs);
    } else if (a.stop) {
        services().audio().stop();
    }
}

void LevelApp::applyDamping() {
    const DampingPreset& d = kDamping[_dampIdx % 3];
    _filter.configure(d.alphaSlow, d.alphaFast, d.deadbandG);
    _stability.configure(d.stabilityDeg);
    _filter.reset();
    _stability.reset();
    _rdA.reset();
    _rdB.reset();
    _rdTotal.reset();
    _rdAngle.reset();
    _magPrimed = false;
}

// -----------------------------------------------------------------------------
//  Motion gate. It compares |a| against a slow baseline instead of exactly 1 g,
//  so a scale error cannot latch MOVING on. The baseline freezes while moving,
//  so a long disturbance cannot drag it.
// -----------------------------------------------------------------------------
void LevelApp::updateMotion(float mag) {
    if (!_magPrimed) {
        _accelMag  = mag;
        _accelRef  = mag;
        _magPrimed = true;
        return;
    }
    _accelMag += (mag - _accelMag) * 0.20f;
    if (!_movingFlag) _accelRef += (_accelMag - _accelRef) * 0.002f;

    const float d = std::fabs(_accelMag - _accelRef);
    if (_movingFlag) {
        if (d < 0.018f) _movingFlag = false;
    } else if (d > 0.045f) {
        _movingFlag = true;
    }
}

void LevelApp::updateReadouts(bool settled) {
    // Two decimals once settled, one while settling.
    const float res = settled ? 0.01f : 0.1f;
    _rdA.configure(res);
    _rdB.configure(res);
    _rdTotal.configure(res);
    _rdAngle.configure(res);

    _rdA.update(_reading.tiltA);
    _rdB.update(_reading.tiltB);
    _rdTotal.update(_reading.total);
    if (_protResult.valid) _rdAngle.update(_protResult.included);
}

void LevelApp::onStop() {
    services().audio().stop();
    if (_dirty) saveCal();
}

// -----------------------------------------------------------------------------
//  Persistence
// -----------------------------------------------------------------------------
void LevelApp::loadCal() {
    Settings s(kInfo.id, /*readOnly*/ true);

    // Load preferences before the calibration record. The record branch
    // returns early on an uncalibrated device and would skip them.
    _vialRangeIdx = static_cast<uint8_t>(s.getInt("range", 0)) % 3;
    _dampIdx      = static_cast<uint8_t>(s.getInt("damp", 1)) % 3;
    _toneIdx      = static_cast<uint8_t>(s.getInt("tone", 0)) % 4;
    _toneSrcIdx   = static_cast<uint8_t>(s.getInt("tonesrc", 0)) % 3;

    CalRecord rec{};
    if (!s.getBlob("cal", &rec, sizeof(rec))) return;
    if (rec.magic != kCalMagic || rec.version != kCalVersion) {
        SD_LOGW("level", "ignoring calibration record v%u", rec.version);
        return;
    }
    AxisCal cal;
    cal.bias     = {rec.bias[0], rec.bias[1], rec.bias[2]};
    cal.gain     = {rec.gain[0], rec.gain[1], rec.gain[2]};
    cal.axesDone = static_cast<uint8_t>(rec.axesDone);
    _inc.setAxisCal(cal);
    _inc.setZeroOffsets({rec.zeroDeg[0], rec.zeroDeg[1], rec.zeroDeg[2]});

    SD_LOGI("level", "calibration loaded (axes 0x%x)", cal.axesDone);
}

void LevelApp::saveCal() {
    Settings s(kInfo.id, /*readOnly*/ false);
    const AxisCal& cal  = _inc.axisCal();
    const Vec3&    zero = _inc.zeroOffsets();

    CalRecord rec{};
    rec.magic    = kCalMagic;
    rec.version  = kCalVersion;
    rec.axesDone = cal.axesDone;
    for (int i = 0; i < 3; ++i) {
        rec.bias[i]    = cal.bias[i];
        rec.gain[i]    = cal.gain[i];
        rec.zeroDeg[i] = zero[i];
    }
    s.putBlob("cal", &rec, sizeof(rec));
    s.putInt("range", _vialRangeIdx);
    s.putInt("damp", _dampIdx);
    s.putInt("tone", _toneIdx);
    s.putInt("tonesrc", _toneSrcIdx);
    _dirty = false;
    SD_LOGI("level", "calibration saved");
}

void LevelApp::clearCal() {
    AxisCal fresh;
    fresh.reset();
    _inc.setAxisCal(fresh);
    _inc.setZeroOffsets({0, 0, 0});
    _inc.clearReference();
    _prot.clear();
    _dirty = true;
    saveCal();
}

// -----------------------------------------------------------------------------
//  Sampling
// -----------------------------------------------------------------------------
void LevelApp::onTick(uint32_t) {
    sampleImu();
    // Call this outside the new-sample branch, so a stalled IMU lets the tone
    // fall silent instead of sticking.
    updateTone(millis());
}

void LevelApp::sampleImu() {
    auto& imu = services().imu();
    if (!imu.poll()) return;

    // Calibrate before filtering. Filtering raw counts smears bias across axes.
    const Vec3 cal = _inc.axisCal().apply(imu.accel());
    updateMotion(cal.norm());

    const Vec3 f = _filter.update(cal.normalized()).normalized();
    _stability.push(f);

    // A settled reading uses the window mean, a better estimate than the newest
    // sample. The mean supports the second decimal.
    _gravity = _stability.stable() ? _stability.mean() : f;

    // The gyroscope half uses the same sample. It reads the calibrated and
    // filtered _gravity instead of the raw accelerometer.
    const uint32_t nowUs = imu.lastSampleUs();
    const float    dt    = (nowUs - _lastImuUs) * 1e-6f;
    _lastImuUs           = nowUs;

    if (_rotCal) {
        // A sample taken while moving spoils the zero; start over.
        if (!isStationary(imu.gyro(), 2.0f)) {
            _gyroCal.reset();
        } else if (_gyroCal.add(imu.gyro())) {
            _gyroZero = _gyroCal.result();
            _gauge.setCalibration(_gyroZero);
            _gauge.setAxis(_rotAxis);
            _gauge.zero(_gravity);
            _rotCal = false;
        }
    } else if (!_hold) {
        _gauge.update(_gravity, imu.gyro(), dt);
    }

    if (_capture.running() && _capture.feed(f)) {
        // Advance the wizard here, outside onDraw, so no frame shows parts of
        // two wizard screens.
        wizardAdvance();
    }
    if (_hold) return;

    _reading    = _inc.solveUnit(_gravity);
    _protResult = _prot.measure(_gravity);
    updateReadouts(_stability.stable() && !moving());
}

// -----------------------------------------------------------------------------
//  Wizards
// -----------------------------------------------------------------------------
int LevelApp::wizardStepCount() const {
    switch (_wizard) {
        case Wizard::Reversal: return 2;
        case Wizard::FlipAxes: return 6;
        default: return 0;
    }
}

const WizStep& LevelApp::wizardStep(int i) const {
    return (_wizard == Wizard::Reversal) ? kReversalSteps[i] : kFlipSteps[i];
}

/// Refuses to capture unless the device is in the pose asked for. A mis-posed
/// capture produces a plausible calibration that is wrong.
bool LevelApp::poseMatches(const WizStep& s) const {
    if (s.axis < 0) return true;
    const float v = _gravity[s.axis];
    return (s.sign > 0) ? (v > 0.94f) : (v < -0.94f);
}

void LevelApp::beginWizard(Wizard kind) {
    _wizard     = kind;
    _wizardStep = 0;
    _wizResult[0] = '\0';
    _capture.abort();
    if (kind == Wizard::Reversal) _rev.begin(_reading.face);
    _screen = Screen::Wizard;
}

void LevelApp::wizardAdvance() {
    _wizCapture[_wizardStep] = _capture.result();
    ++_wizardStep;
    _capture.abort();
    if (_wizardStep >= wizardStepCount()) wizardFinish();
}

void LevelApp::wizardFinish() {
    if (_wizard == Wizard::Reversal) {
        _rev.capture(_wizCapture[0]);
        _rev.capture(_wizCapture[1]);

        // Reversal fixes only the two axes in the face's plane; leave the third.
        Vec3 zero = _inc.zeroOffsets();
        int  a, b;
        _rev.face().planeAxes(a, b);
        zero[a] = _rev.errorDeg()[a];
        zero[b] = _rev.errorDeg()[b];
        _inc.setZeroOffsets(zero);

        std::snprintf(_wizResult, sizeof(_wizResult), "zero %+.2f / %+.2f deg",
                      static_cast<double>(zero[a]), static_cast<double>(zero[b]));
        SD_LOGI("level", "err %+.3f/%+.3f  surf %+.3f/%+.3f",
                zero[a], zero[b], _rev.surfaceTiltA(), _rev.surfaceTiltB());
    } else {
        AxisCal cal = _inc.axisCal();
        for (int axis = 0; axis < 3; ++axis) {
            cal.applyFlipPair(axis, _wizCapture[axis * 2], _wizCapture[axis * 2 + 1]);
        }
        _inc.setAxisCal(cal);
        std::snprintf(_wizResult, sizeof(_wizResult), "bias %+.1f %+.1f %+.1f mg",
                      static_cast<double>(cal.bias.x * 1000.0f),
                      static_cast<double>(cal.bias.y * 1000.0f),
                      static_cast<double>(cal.bias.z * 1000.0f));
        SD_LOGI("level", "flip cal: gain %.4f %.4f %.4f",
                cal.gain.x, cal.gain.y, cal.gain.z);
    }

    _dirty = true;
    saveCal();
    _filter.reset();
    _stability.reset();
    _wizard = Wizard::None;
    _screen = Screen::Menu;
    apps().toast("calibrated", ui::theme::kOk, 1600);
}

// -----------------------------------------------------------------------------
//  Input
// -----------------------------------------------------------------------------
bool LevelApp::onEvent(const InputEvent& ev) {
    // ---- wizard --------------------------------------------------------------
    if (_screen == Screen::Wizard) {
        if (ev.click(Btn::A)) {
            if (_capture.running()) return true;  // already going
            if (!poseMatches(wizardStep(_wizardStep))) {
                apps().toast("wrong orientation", ui::theme::kErr);
                return true;
            }
            if (!_stability.stable()) {
                apps().toast("hold still", ui::theme::kWarn);
                return true;
            }
            _capture.start(kCaptureSamples);
            return true;
        }
        if (ev.click(Btn::B) || ev.type == EvType::Back) {
            _capture.abort();
            _wizard = Wizard::None;
            _screen = Screen::Menu;
            return true;
        }
        return true;  // the wizard owns every gesture while it is up
    }

    // ---- in-app menu ---------------------------------------------------------
    if (_screen == Screen::Menu) {
        if (ev.click(Btn::B) || (ev.type == EvType::Repeat && ev.btn == Btn::B)) {
            _menu.next();
            return true;
        }
        if (ev.longPress(Btn::A)) { _menu.prev(); return true; }
        if (ev.type == EvType::Back) { _screen = _menuFrom; return true; }
        if (ev.click(Btn::A)) {
            switch (_menu.selected()) {
                case kMenuHold:
                    _hold = !_hold;
                    apps().toast(_hold ? "hold on" : "hold off", ui::theme::kAccent);
                    _screen = _menuFrom;
                    break;
                case kMenuTone:
                    setTone(_toneIdx + 1);
                    _dirty = true;
                    apps().toast(kToneName[_toneIdx], ui::theme::kCyan);
                    break;
                case kMenuToneSrc:
                    _toneSrcIdx = (_toneSrcIdx + 1) % 3;
                    _toneSched.reset();
                    _dirty      = true;
                    break;
                case kMenuDamping:
                    _dampIdx = (_dampIdx + 1) % 3;
                    applyDamping();
                    _dirty = true;
                    apps().toast(kDamping[_dampIdx].name, ui::theme::kCyan);
                    break;
                case kMenuRotAxis:
                    _rotAxis = static_cast<RotAxis>(
                        (static_cast<int>(_rotAxis) + 1) % 5);
                    _gauge.setAxis(_rotAxis);
                    _gauge.zero(_gravity);
                    apps().toast(kRotAxisName[static_cast<int>(_rotAxis)],
                                 ui::theme::kCyan);
                    break;
                case kMenuReversal: beginWizard(Wizard::Reversal); break;
                case kMenuFlip:     beginWizard(Wizard::FlipAxes); break;
                case kMenuRange: {
                    _vialRangeIdx = (_vialRangeIdx + 1) % 3;
                    // The tone spans the same range as the vial.
                    ToneMapConfig tc = _toneMap.config();
                    tc.rangeDeg      = kVialRanges[_vialRangeIdx];
                    _toneMap.configure(tc);
                    _dirty = true;
                    break;
                }
                case kMenuClear:
                    clearCal();
                    apps().toast("calibration cleared", ui::theme::kWarn);
                    _screen = _menuFrom;
                    break;
                default: break;
            }
            return true;
        }
        return true;
    }

    // ---- measuring screens ---------------------------------------------------
    if (ev.type == EvType::Menu) {
        _menuFrom = _screen;
        _screen   = Screen::Menu;
        return true;
    }

    if (ev.click(Btn::B)) {
        switch (_screen) {
            case Screen::Level:      _screen = Screen::Protractor; break;
            case Screen::Protractor: enterRotation();              break;
            default:                 _screen = Screen::Level;      break;
        }
        return true;
    }

    if (ev.click(Btn::A)) {
        if (_screen == Screen::Rotation) {
            if (!_rotCal) {
                _gauge.zero(_gravity);
                apps().toast("rotation zeroed", ui::theme::kOk);
            }
        } else if (_screen == Screen::Level) {
            _inc.setReference(_gravity);
            apps().toast("zeroed to surface", ui::theme::kOk);
        } else if (!_prot.hasReference()) {
            _prot.setReference(_gravity);
            apps().toast("reference set", ui::theme::kOk);
        } else {
            _hold = !_hold;
            apps().toast(_hold ? "hold on" : "hold off", ui::theme::kAccent);
        }
        return true;
    }

    if (ev.longPress(Btn::A)) {
        if (_screen == Screen::Rotation) {
            enterRotation();  // re-measure the gyro's own zero
            apps().toast("measuring gyro zero", ui::theme::kAccent);
        } else if (_screen == Screen::Level) {
            _inc.clearReference();
            apps().toast("zero cleared - gravity", ui::theme::kAccent);
        } else {
            _prot.clear();
            _hold = false;
            apps().toast("reference cleared", ui::theme::kAccent);
        }
        return true;
    }

    return false;  // everything else, including Back, falls through to the shell
}

// -----------------------------------------------------------------------------
//  Rotation
// -----------------------------------------------------------------------------
void LevelApp::enterRotation() {
    _screen = Screen::Rotation;
    _gyroCal.reset();
    _rotCal = true;
}

// -----------------------------------------------------------------------------
//  Chrome
// -----------------------------------------------------------------------------
const char* LevelApp::hintA() const {
    switch (_screen) {
        case Screen::Wizard: return _capture.running() ? "capturing..." : "A capture";
        case Screen::Menu:   return "A select";
        case Screen::Rotation:
            return _rotCal ? "hold still" : "A zero   hold A recal";
        case Screen::Level:  return "A zero";
        default:             return _prot.hasReference() ? "A hold" : "A set ref";
    }
}

const char* LevelApp::hintB() const {
    switch (_screen) {
        case Screen::Wizard: return "B cancel";
        case Screen::Menu:   return "B next";
        default:             return "B mode  A+B menu";
    }
}

const char* LevelApp::badge() const {
    if (_screen == Screen::Rotation) {
        if (_rotCal) return "CAL";
        return kRotAxisName[static_cast<int>(_rotAxis)];
    }
    if (_hold) return "HOLD";
    if (_screen == Screen::Level && _inc.hasReference()) return "REL";
    if (!_inc.axisCal().complete() && _inc.zeroOffsets().norm() == 0.0f) return "UNCAL";
    return nullptr;
}

uint16_t LevelApp::badgeColour() const {
    if (_screen == Screen::Rotation)
        return _rotCal ? ui::theme::kWarn : ui::theme::kAccent;
    if (_hold) return ui::theme::kAccent;
    if (_screen == Screen::Level && _inc.hasReference()) return ui::theme::kCyan;
    return ui::theme::kWarn;
}

// -----------------------------------------------------------------------------
void LevelApp::onDraw(ui::Canvas& c) {
    switch (_screen) {
        case Screen::Level:      drawLevel(c); break;
        case Screen::Protractor: drawProtractor(c); break;
        case Screen::Rotation:   drawRotation(c); break;
        case Screen::Menu:       drawMenu(c); break;
        case Screen::Wizard:     drawWizard(c); break;
    }
}

SD_REGISTER_APP(LevelApp, kInfo)

}  // namespace sd::level
