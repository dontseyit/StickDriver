// -----------------------------------------------------------------------------
//  THROW: the height of a throw, from its time in free fall.
//
//  Toss the stick up, catch it and read the height. Free fall reads zero g, so
//  the time between release and catch is the flight time, and h = g t^2 / 8.
//  The measurement is in mathx/Flight.h.
//
//  The app cannot tell whether the catch was at the release height. A catch
//  thirty centimetres lower reads fifteen per cent high on a one metre throw.
//  Every reading in free fall is the same zero, so no sample shows the error.
//  The screen says so under the number, unless a spin warning takes that line.
//
//  The app raises the BMI270 from its power-on 100 Hz to 400. Each end of the
//  flight is uncertain by one sample period. A one-second throw is therefore
//  good to about four per cent, five centimetres, at 100 Hz, and to about one
//  per cent at 400. AppManager::startApp() sets the rate back to 100 Hz for the
//  next app. See ImuService::setSampleRate().
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "core/AppManager.h"
#include "mathx/Flight.h"
#include "services/ServiceHub.h"
#include "services/Settings.h"
#include "ui/Widgets.h"

#include <M5Unified.h>

#include <cstdio>

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "throw",
    .title    = "THROW",
    .subtitle = "how high did that go",
    .group    = "MEASURE",
    .order    = 110,
    .needs    = Cap::Display | Cap::Imu,
    .rotation = 1,
    // Well above the sensor rate. poll() takes one sample per call, so a tick
    // slower than the BMI270 would set the timing resolution.
    .tickHz   = 1500,
    .drawHz   = 12,
    .accent   = ui::theme::kAccent,
    .what     = "Throw it up and catch it, and it tells you how high it went from its time in free fall.",
    .how      = "Just throw it. A clears the session, B shows every throw, hold A clears the record.",
    .care     = "Reads high if you catch it lower than you threw it. And it is made of glass.",
};

/// Accelerometer rate while the app runs. 400 Hz puts each end of the flight
/// inside 2.5 ms, a centimetre on a one-second throw.
constexpr uint16_t kRateHz = 400;

/// How many throws the session list keeps.
constexpr int kHistory = 8;

constexpr const char* kKeyRecord = "rec";
constexpr const char* kKeyRecAir = "recair";

/// The second hold must come within this time to clear the record.
constexpr uint32_t kConfirmMs = 4000;

enum Screen : uint8_t { kMain, kList };

}  // namespace

// -----------------------------------------------------------------------------
class ThrowApp : public App {
public:
    void onStart() override {
        auto& imu = services().imu();
        _fast     = imu.setSampleRate(kRateHz);
        _det.reset();

        Settings s(kInfo.id, /*readOnly*/ true);
        if (s.ok()) {
            _recordM   = s.getFloat(kKeyRecord, 0.0f);
            _recordUs  = static_cast<uint32_t>(s.getInt(kKeyRecAir, 0));
        }
    }

    // -- input ---------------------------------------------------------------
    bool onEvent(const InputEvent& ev) override {
        if (ev.click(Btn::B)) {
            _screen  = (_screen == kMain) ? kList : kMain;
            _confirm = 0;
            return true;
        }
        if (ev.longPress(Btn::A) || ev.type == EvType::Menu) {
            // Clearing the record takes two holds. The record is all the app
            // stores.
            if (_confirm != 0 && (millis() - _confirm) < kConfirmMs) {
                clearRecord();
            } else {
                _confirm = millis();
                apps().toast("hold A again to clear the record", ui::theme::kWarn,
                             kConfirmMs);
            }
            return true;
        }
        if (ev.click(Btn::A)) {
            _confirm = 0;
            clearSession();
            return true;
        }
        return false;
    }

    // -- sampling ------------------------------------------------------------
    void onTick(uint32_t) override {
        auto& imu = services().imu();
        if (!imu.available()) return;
        if (!imu.poll()) return;

        Throw t;
        if (_det.update(imu.accel().norm(), imu.gyro().norm(),
                        imu.lastSampleUs(), t)) {
            record(t);
            _det.clearMiss();
            return;
        }

        // Name a refused fall in a toast. Without it, a refused drop looks
        // like a broken app.
        const ThrowMiss m = _det.lastMiss();
        if (m != ThrowMiss::None) {
            _det.clearMiss();
            apps().toast(throwMissName(m), ui::theme::kWarn, 2400);
        }
    }

    void onDraw(ui::Canvas& c) override {
        if (_screen == kList) drawList(c);
        else                  drawMain(c);
    }

    const char* hintA() const override {
        return (_count > 0) ? "A clear   hold A record" : "hold A clears the record";
    }
    const char* hintB() const override {
        return (_screen == kMain) ? "B every throw" : "B back";
    }
    const char* badge() const override {
        static char buf[16];
        if (_det.airborne()) return "AIR";
        if (_count == 0) return nullptr;
        std::snprintf(buf, sizeof(buf), "%d", _count);
        return buf;
    }
    uint16_t badgeColour() const override {
        return _det.airborne() ? ui::theme::kOk : ui::theme::kCyan;
    }

private:
    // -- results -------------------------------------------------------------
    void record(const Throw& t) {
        for (int i = kHistory - 1; i > 0; --i) _hist[i] = _hist[i - 1];
        _hist[0] = t;
        if (_count < kHistory) ++_count;
        ++_total;

        _wasBest   = t.heightM > _bestM;
        _wasRecord = t.heightM > _recordM;
        if (_wasBest) _bestM = t.heightM;
        if (_wasRecord) {
            _recordM  = t.heightM;
            _recordUs = t.airUs;
            saveRecord();
        }
    }

    void clearSession() {
        _count     = 0;
        _total     = 0;
        _bestM     = 0.0f;
        _wasBest   = false;
        _wasRecord = false;
        for (auto& h : _hist) h = Throw{};
        apps().toast("session cleared", ui::theme::kDim);
    }

    void clearRecord() {
        _recordM  = 0.0f;
        _recordUs = 0;
        _confirm  = 0;
        saveRecord();
        apps().toast("record cleared", ui::theme::kWarn);
    }

    void saveRecord() {
        Settings s(kInfo.id, /*readOnly*/ false);
        if (!s.ok()) return;
        s.putFloat(kKeyRecord, _recordM);
        s.putInt(kKeyRecAir, static_cast<int32_t>(_recordUs));
    }

    bool haveResult() const { return _count > 0 && _hist[0].valid; }

    // -- drawing -------------------------------------------------------------
    void drawMain(ui::Canvas& c) {
        const Throw& t = _hist[0];

        // The state line: the current state on the left, the last throw's
        // launch and catch peaks on the right.
        const char* state = "throw it";
        uint16_t    tint  = ui::theme::kDim;
        if (_det.airborne()) {
            state = "in the air";
            tint  = ui::theme::kOk;
        } else if (_wasRecord && haveResult()) {
            state = "NEW RECORD";
            tint  = ui::theme::kAccent;
        } else if (_wasBest && haveResult()) {
            state = "best so far";
            tint  = ui::theme::kOk;
        } else if (haveResult()) {
            state = "caught";
            tint  = ui::theme::kCyan;
        }
        c.textAt(6, 22, state, tint, &fonts::Font2, middle_left);

        if (haveResult()) {
            c.textf(c.w() - 6, 22, ui::theme::kFaint, &fonts::Font0, middle_right,
                    "%.1fg up  %.0fg down", static_cast<double>(t.launchG),
                    static_cast<double>(t.catchG));
        }

        if (!haveResult()) {
            drawEmpty(c);
            return;
        }

        // The height, in the largest font. Measure the text, so the unit sits
        // against the digits whatever their width.
        char num[16];
        std::snprintf(num, sizeof(num), "%.2f", static_cast<double>(t.heightM));
        c.setFont(&fonts::FreeSansBold24pt7b);
        const int tw = c.textWidth(num);
        const int x  = (c.w() - tw) / 2 - 10;
        c.textAt(x, 50, num,
                 _wasRecord ? ui::theme::kAccent
                            : (_wasBest ? ui::theme::kOk : ui::theme::kText),
                 &fonts::FreeSansBold24pt7b, middle_left);
        c.textAt(x + tw + 4, 58, "m", ui::theme::kDim, &fonts::Font0, middle_left);

        c.textf(c.w() / 2, 76, ui::theme::kDim, &fonts::Font0, middle_center,
                "%.2f s in the air", static_cast<double>(t.airUs) * 1e-6);

        c.rule(84, ui::theme::kLine, 4);

        c.textf(6, 94, ui::theme::kDim, &fonts::Font0, middle_left, "best %.2f",
                static_cast<double>(_bestM));
        if (_recordM > 0.0f) {
            c.textf(c.w() - 6, 94, ui::theme::kFaint, &fonts::Font0, middle_right,
                    "record %.2f", static_cast<double>(_recordM));
        }

        // The spin warning for a throw that spun past spinWarnDps. Every other
        // throw shows the catch-height error, which the app cannot measure.
        if (t.spinDps > _det.config().spinWarnDps) {
            c.textf(c.w() / 2, 108, ui::theme::kWarn, &fonts::Font0, middle_center,
                    "spun %.0f deg/s - read it twice",
                    static_cast<double>(t.spinDps));
        } else {
            c.textAt(c.w() / 2, 108, "reads high if you catch it low",
                     ui::theme::kFaint, &fonts::Font0, middle_center);
        }
    }

    void drawEmpty(ui::Canvas& c) {
        c.textAt(c.w() / 2, 48, "throw it straight up and catch it",
                 ui::theme::kDim, &fonts::Font0, middle_center);
        c.textAt(c.w() / 2, 62, "flat, no spin, caught where thrown",
                 ui::theme::kFaint, &fonts::Font0, middle_center);

        // The record to beat. Below it, the live |a| and the sample rate show
        // the sensor is running.
        c.rule(74, ui::theme::kLine, 4);
        if (_recordM > 0.0f) {
            c.textf(c.w() / 2, 86, ui::theme::kAccent, &fonts::Font0, middle_center,
                    "record to beat  %.2f m", static_cast<double>(_recordM));
        }
        c.textf(6, 106, ui::theme::kFaint, &fonts::Font0, middle_left, "%.2f g",
                static_cast<double>(_det.lastG()));
        c.textf(c.w() - 6, 106, ui::theme::kFaint, &fonts::Font0, middle_right,
                "%u Hz", static_cast<unsigned>(_fast ? kRateHz : 100));
    }

    void drawList(ui::Canvas& c) {
        c.textAt(6, 22, "every throw", ui::theme::kText, &fonts::Font2, middle_left);
        if (_total > 0) {
            c.textf(c.w() - 6, 22, ui::theme::kFaint, &fonts::Font0, middle_right,
                    "%d thrown", _total);
        }
        c.rule(32, ui::theme::kLine, 4);

        if (_count == 0) {
            c.textAt(c.w() / 2, 60, "nothing thrown yet", ui::theme::kDim,
                     &fonts::Font0, middle_center);
            return;
        }

        int y = 40;
        for (int i = 0; i < _count; ++i) {
            const Throw&   t    = _hist[i];
            const bool     best = (t.heightM >= _bestM - 0.0005f);
            const uint16_t tint = best ? ui::theme::kOk
                                       : (i == 0 ? ui::theme::kText : ui::theme::kDim);

            c.textAt(6, y, best ? ">" : " ", ui::theme::kOk, &fonts::Font0,
                     middle_left);
            c.textf(16, y, tint, &fonts::Font0, middle_left, "%.2f m",
                    static_cast<double>(t.heightM));
            c.textf(74, y, ui::theme::kFaint, &fonts::Font0, middle_left, "%.2f s",
                    static_cast<double>(t.airUs) * 1e-6);
            c.textf(132, y, ui::theme::kFaint, &fonts::Font0, middle_left,
                    "%.0fg", static_cast<double>(t.catchG));
            if (t.spinDps > _det.config().spinWarnDps) {
                c.textAt(174, y, "spun", ui::theme::kWarn, &fonts::Font0,
                         middle_left);
            }
            y += 10;
        }
    }

    FlightDetector _det;
    Throw          _hist[kHistory]{};
    int            _count = 0;
    int            _total = 0;

    float    _bestM     = 0.0f;
    float    _recordM   = 0.0f;
    uint32_t _recordUs  = 0;
    bool     _wasBest   = false;
    bool     _wasRecord = false;

    uint32_t _confirm = 0;
    Screen   _screen  = kMain;
    bool     _fast    = false;
};

SD_REGISTER_APP(ThrowApp, kInfo)

}  // namespace sd
