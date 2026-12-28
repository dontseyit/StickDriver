// -----------------------------------------------------------------------------
//  SHOCK LOG: one accelerometer, armed two ways.
//
//  SHOCK   Fix it to a parcel or a drone and arm it. Afterwards it lists each
//          impact's peak g and its time since arming.
//  TILT    Fix it to a toolbox and arm it. It sounds an alarm when the box is
//          moved. Both modes read the same samples.
//
//  The app keeps the BMI270 at its default 100 Hz and +/-8 g. An impact
//  shorter than about 10 ms is under-read, and anything past 8 g pins the
//  sensor. A clipped event reads ">=8 g" and shows no number. See
//  mathx/ShockDetect.h.
//
//  The app sets no dim time of its own, so the panel dims and blanks on the
//  device's timers. Logging and the alarm continue while the panel is dark.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "core/AppManager.h"
#include "mathx/ShockDetect.h"
#include "services/ServiceHub.h"
#include "services/Settings.h"
#include "ui/Widgets.h"

#include <M5Unified.h>

#include <cstdio>

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "shocklog",
    .title    = "SHOCK LOG",
    .subtitle = "peak g logger / tilt alarm",
    .group    = "MEASURE",
    .parent   = "shake",
    .needs    = Cap::Display | Cap::Imu,
    .rotation = 1,
    .tickHz   = 200,
    .drawHz   = 15,
    .accent   = ui::theme::kErr,
    .what     = "Peak-g logger with timestamps, or a tilt alarm that sounds when the toolbox moves.",
    .how      = "A arms and disarms. B swaps logger and alarm.",
    .care     = "It pins at 8 g and samples at 100 Hz, so a short impact reads low. Clipped shows >= 8 g.",
};

enum Mode : uint8_t { kShock = 0, kTilt, kModeCount };

constexpr int      kLogSize     = 24;
constexpr float    kThresholds[4] = {1.5f, 2.0f, 3.0f, 5.0f};
constexpr float    kTiltAngles[4] = {5.0f, 10.0f, 20.0f, 45.0f};

class ShockLoggerApp : public App {
public:
    void onStart() override {
        Settings s(kInfo.id, true);
        _mode   = static_cast<Mode>(s.getInt("mode", 0) % kModeCount);
        _thrIdx = static_cast<uint8_t>(s.getInt("thr", 1)) % 4;
        _tiltIdx = static_cast<uint8_t>(s.getInt("tilt", 1)) % 4;
        applyConfig();
    }

    void onStop() override {
        stopAlarm();
        apps().requestCaps(0);
        Settings s(kInfo.id, false);
        s.putInt("mode", _mode);
        s.putInt("thr", _thrIdx);
        s.putInt("tilt", _tiltIdx);
    }

    bool onEvent(const InputEvent& ev) override {

        if (ev.click(Btn::A)) { _armed ? disarm() : arm(); return true; }
        if (ev.longPress(Btn::A)) {
            if (!_armed) { clearLog(); apps().toast("log cleared", ui::theme::kAccent); }
            return true;
        }
        if (ev.click(Btn::B)) {
            if (_armed) { apps().toast("disarm first", ui::theme::kWarn); return true; }
            _mode = static_cast<Mode>((_mode + 1) % kModeCount);
            return true;
        }
        if (ev.type == EvType::Menu) {
            if (_armed) return true;
            if (_mode == kShock) _thrIdx = (_thrIdx + 1) % 4;
            else                 _tiltIdx = (_tiltIdx + 1) % 4;
            applyConfig();
            return true;
        }
        return false;
    }

    void onTick(uint32_t) override {
        auto& imu = services().imu();
        if (imu.poll()) {
            const Vec3&    a   = imu.accel();
            const uint32_t now = millis();

            if (_armed && _mode == kShock) {
                ShockEvent ev;
                if (_shock.update(a, now - _armedAt, ev)) push(ev);
            } else if (_armed && _mode == kTilt) {
                if (_tilt.update(a, now)) {
                    _triggeredAt = now;
                    startAlarm();
                }
            } else {
                // Disarmed: the live bar and PEAK still follow the sensor.
                _shock.update(a, 0, _scratch);
            }
        }
        runAlarm();
    }

    void onDraw(ui::Canvas& c) override {
        if (_mode == kShock) drawShock(c);
        else                 drawTilt(c);
    }

    const char* hintA() const override { return _armed ? "A disarm" : "A arm"; }
    const char* hintB() const override {
        return _armed ? "hold B  back" : "B mode  A+B threshold";
    }
    const char* badge() const override {
        if (_tilt.triggered()) return "ALARM";
        return _armed ? "ARMED" : nullptr;
    }
    uint16_t badgeColour() const override {
        return _tilt.triggered() ? ui::theme::kErr : ui::theme::kOk;
    }

private:
    void applyConfig() {
        ShockDetector::Config sc;
        sc.thresholdG = kThresholds[_thrIdx];
        _shock.configure(sc);

        TiltWatch::Config tc;
        tc.tiltDeg = kTiltAngles[_tiltIdx];
        _tilt.configure(tc);
    }

    void arm() {
        _armedAt = millis();
        _armed   = true;
        if (_mode == kShock) {
            _shock.reset();
            clearLog();
            apps().toast("armed - logging", ui::theme::kOk);
        } else {
            // Claim the speaker at arm time, so the alarm sounds the moment it
            // trips.
            apps().requestCaps(caps(Cap::Speaker));
            services().audio().setVolumePercent(100);
            _tilt.arm(services().imu().accel().normalized());
            apps().toast("armed - do not move", ui::theme::kOk);
        }
    }

    void disarm() {
        _armed = false;
        _tilt.disarm();
        stopAlarm();
        apps().requestCaps(0);
        apps().toast("disarmed", ui::theme::kAccent);
    }

    void clearLog() { _count = 0; _head = 0; _shock.reset(); }

    void push(const ShockEvent& ev) {
        _log[_head] = ev;
        _head       = (_head + 1) % kLogSize;
        if (_count < kLogSize) ++_count;
    }

    // -- alarm ---------------------------------------------------------------
    void startAlarm() { _alarmOn = true; _alarmStep = 0; _alarmNext = 0; }
    void stopAlarm() {
        if (_alarmOn) services().audio().stop();
        _alarmOn = false;
    }
    void runAlarm() {
        if (!_alarmOn || !services().audio().available()) return;
        const uint32_t now = millis();
        if (now < _alarmNext) return;
        _alarmNext = now + 320;
        // Two alternating tones carry further than one steady note. Both sit
        // in the band the speaker can produce.
        services().audio().beep((_alarmStep++ & 1) ? 2600.0f : 1900.0f, 300);
    }

    // -- drawing -------------------------------------------------------------
    static void fmtTime(char* out, size_t n, uint32_t ms) {
        const uint32_t s = ms / 1000;
        std::snprintf(out, n, "%02u:%02u", static_cast<unsigned>((s / 60) % 100),
                      static_cast<unsigned>(s % 60));
    }

    void drawShock(ui::Canvas& c) {
        const int top = ui::theme::kBarH + 4;

        c.textAt(4, top + 4, "PEAK", ui::theme::kDim, &fonts::Font0, middle_left);
        if (_shock.peakSinceReset() <= 0.0f) {
            c.textAt(40, top + 6, "--", ui::theme::kFaint,
                     &fonts::FreeSansBold12pt7b, middle_left);
        } else if (_shock.peakClipped()) {
            // A clipped peak is a lower bound, so show >=8 g and no number.
            c.textAt(40, top + 6, ">=8 g", ui::theme::kErr,
                     &fonts::FreeSansBold12pt7b, middle_left);
            c.textAt(c.w() - 4, top + 4, "CLIPPED", ui::theme::kErr, &fonts::Font0,
                     middle_right);
        } else {
            c.textf(40, top + 6, ui::theme::kText, &fonts::FreeSansBold12pt7b,
                    middle_left, "%.2f g", static_cast<double>(_shock.peakSinceReset()));
        }

        c.textf(c.w() - 4, top + 16, ui::theme::kFaint, &fonts::Font0, middle_right,
                "thr %.1f g", static_cast<double>(kThresholds[_thrIdx]));
        c.rule(top + 24, ui::theme::kLine, 4);

        // Live magnitude bar, full scale 8 g. It shows the app is sampling.
        const float mag = _shock.lastMagnitude();
        int barW = static_cast<int>((mag / 8.0f) * (c.w() - 8));
        if (barW < 1) barW = 1;
        if (barW > c.w() - 8) barW = c.w() - 8;
        c.fillRect(4, top + 28, barW, 3,
                   (mag > kThresholds[_thrIdx]) ? ui::theme::kErr : ui::theme::kOk);

        int y = top + 38;
        if (_count == 0) {
            c.textAt(c.w() / 2, y + 12, _armed ? "watching..." : "press A to arm",
                     ui::theme::kFaint, &fonts::Font0, middle_center);
        }
        char t[8];
        for (int i = 0; i < _count && i < 5; ++i) {
            const int   idx = (_head - 1 - i + kLogSize * 2) % kLogSize;
            const auto& e   = _log[idx];
            fmtTime(t, sizeof(t), e.atMs);
            c.textAt(4, y, t, ui::theme::kDim, &fonts::Font0, middle_left);
            if (e.clipped) {
                c.textAt(44, y, ">=8 g", ui::theme::kErr, &fonts::Font0, middle_left);
            } else {
                c.textf(44, y, ui::theme::kText, &fonts::Font0, middle_left, "%.2f g",
                        static_cast<double>(e.peakG));
            }
            c.textf(96, y, ui::theme::kFaint, &fonts::Font0, middle_left, "%u ms",
                    static_cast<unsigned>(e.durMs));
            if (e.freeFall) {
                c.textAt(140, y, "DROP", ui::theme::kWarn, &fonts::Font0, middle_left);
            }
            y += 11;
        }

        c.textf(4, c.h() - ui::theme::kFootH - 8, ui::theme::kFaint, &fonts::Font0,
                middle_left, "%d events   100 Hz / 8 g sensor limit", _count);
    }

    void drawTilt(ui::Canvas& c) {
        const int top = ui::theme::kBarH + 4;
        const bool trip = _tilt.triggered();

        if (trip) {
            // Flash the whole screen, so the alarm reads from across a
            // workshop.
            c.fillRect(0, top, c.w(), c.h() - top - ui::theme::kFootH,
                       (millis() / 250) & 1 ? ui::theme::kErr : ui::theme::kBg);
            c.textAt(c.w() / 2, top + 34, "MOVED", ui::theme::kText,
                     &fonts::FreeSansBold18pt7b, middle_center);
            char t[8];
            fmtTime(t, sizeof(t), _triggeredAt - _armedAt);
            c.textf(c.w() / 2, top + 64, ui::theme::kText, &fonts::Font0, middle_center,
                    "at %s after arming", t);
            return;
        }

        c.textAt(c.w() / 2, top + 26, _armed ? "SECURE" : "DISARMED",
                 _armed ? ui::theme::kOk : ui::theme::kDim,
                 &fonts::FreeSansBold18pt7b, middle_center);

        c.textf(c.w() / 2, top + 54, ui::theme::kDim, &fonts::Font0, middle_center,
                "moved %.1f of %.0f deg allowed",
                static_cast<double>(_tilt.deviationDeg()),
                static_cast<double>(kTiltAngles[_tiltIdx]));

        // Travel bar toward the trip point.
        const int   w   = c.w() - 40;
        float       f   = _tilt.deviationDeg() / kTiltAngles[_tiltIdx];
        if (f > 1.0f) f = 1.0f;
        c.drawRect(20, top + 66, w, 8, ui::theme::kLine);
        c.fillRect(21, top + 67, static_cast<int>((w - 2) * f), 6,
                   f > 0.7f ? ui::theme::kWarn : ui::theme::kOk);

        if (_armed) {
            char t[8];
            fmtTime(t, sizeof(t), millis() - _armedAt);
            c.textf(c.w() / 2, top + 88, ui::theme::kFaint, &fonts::Font0,
                    middle_center, "watching for %s", t);
        } else {
            c.textAt(c.w() / 2, top + 88, "place it, then press A to arm",
                     ui::theme::kFaint, &fonts::Font0, middle_center);
        }
    }

    ShockDetector _shock;
    TiltWatch     _tilt;
    ShockEvent    _scratch{};
    ShockEvent    _log[kLogSize]{};
    int           _count = 0, _head = 0;

    Mode     _mode        = kShock;
    uint8_t  _thrIdx      = 1;
    uint8_t  _tiltIdx     = 1;
    bool     _armed       = false;
    bool     _alarmOn     = false;
    uint8_t  _alarmStep   = 0;
    uint32_t _alarmNext   = 0;
    uint32_t _armedAt     = 0;
    uint32_t _triggeredAt = 0;
};

}  // namespace

SD_REGISTER_APP(ShockLoggerApp, kInfo)

}  // namespace sd
