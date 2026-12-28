// -----------------------------------------------------------------------------
//  VIBRATION: the spectrum of the surface the stick is pressed against.
//
//  Press the stick against a printer frame, a motor mount, a fan shroud or a
//  bearing housing, and it names the dominant frequency. ANALYSER measures the
//  sound in the room and this app measures the structure, so the two can
//  disagree. A panel can be silent and still shake at 40 Hz.
//
//  M5Unified leaves the BMI270 at its power-on 100 Hz. A spectrum then stops at
//  50 Hz, below most of a 3D printer's frame resonances. The app asks
//  ImuService for 400 Hz and reports the rate it gets. The part's anti-alias
//  filter stays as the driver set it, because that filter follows the rate.
//
//  The sensor has no DMA path, so the app reads samples one at a time, and a
//  missed sample puts a step in the transform. A frame push costs about ten
//  milliseconds, four samples at 400 Hz. Drawing is therefore suspended while a
//  block fills, and the display refreshes between blocks.
//
//  The hold on the panel has a deadline. The app counts samples to measure the
//  rate, and sizes the block from the count. A block that overruns its
//  deadline is abandoned, and the rate is measured again.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "core/AppManager.h"
#include "mathx/Spectrum.h"
#include "mathx/Vec3.h"
#include "services/ServiceHub.h"
#include "ui/Widgets.h"

#include <M5Unified.h>

#include <cmath>
#include <cstdio>

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "vibe",
    .title    = "VIBRATION",
    .subtitle = "find what a machine is shaking at",
    .group    = "MEASURE",
    .parent   = "shake",
    .needs    = Cap::Display | Cap::Imu,
    .rotation = 1,
    // Several times the fastest sensor rate, so no sample is missed. A free
    // running tick would poll I2C 20k times a second for 400 samples.
    .tickHz   = 1500,
    .drawHz   = 20,
    .accent   = ui::theme::kCyan,
    .what     = "Structural spectrum from the accelerometer, 0 to 200 Hz, with the peak in milli-g and rpm.",
    .how      = "A picks the axis. B holds peaks while you sweep.",
    .care     = "Hold it firmly against the work, or you are measuring your own hand.",
};

constexpr int kMaxN    = 256;
constexpr int kMaxBins = kMaxN / 2;
/// The first bin the peak search and the plot read. Below about 3 Hz the
/// signal is the hand holding the device.
constexpr int kFirstBin = 2;
/// A gap wider than this many sample periods means a sample was missed. The
/// block restarts.
constexpr float kGapFactor = 1.75f;
/// How long the app counts samples to measure the rate.
constexpr uint32_t kMeasureMs = 350;
/// The longest time one block may hold the panel.
constexpr uint32_t kMaxHoldMs = 1200;

const char* axisName(int a) { return (a == 0) ? "X" : (a == 1) ? "Y" : "Z"; }

// -----------------------------------------------------------------------------
class VibrationApp : public App {
public:
    void onStart() override {
        services().imu().setSampleRate(_want);
        clearHold();
        beginMeasure();
    }

    const char* badge() const override { return _holdOn ? "HOLD" : nullptr; }
    uint16_t badgeColour() const override { return ui::theme::kCyan; }

    // -------------------------------------------------------------------------
    void onTick(uint32_t) override {
        auto&          imu = services().imu();
        const uint32_t now = millis();

        switch (_phase) {
            case kMeasuring: {
                // Drawing stays on in this phase, so the app shows a screen as
                // soon as it opens.
                if (imu.poll()) ++_count;
                if (now - _phaseStart < kMeasureMs) return;
                finishMeasure();
                return;
            }

            case kFilling: {
                // Suspend drawing while the block fills, because a frame push
                // costs four samples. The deadline below ends the hold.
                apps().suspendDrawing(30);
                if (now - _phaseStart > _deadlineMs) { abandon(); return; }

                if (!imu.poll()) return;
                const uint32_t us = imu.lastSampleUs();
                if (_count > 0 && (us - _prevUs) > _gapUs) {
                    ++_dropped;
                    _count = 0;  // a gap puts a step in the transform: restart
                    return;
                }
                _prevUs = us;

                const Vec3& a   = imu.accel();
                _buf[0][_count] = a.x;
                _buf[1][_count] = a.y;
                _buf[2][_count] = a.z;
                if (++_count >= _n) {
                    analyse();
                    _stall     = 0;
                    _phase     = kShowing;
                    _showUntil = now + 220;
                }
                return;
            }

            default:
                if (now >= _showUntil) beginFill(now);
                return;
        }
    }

    bool onEvent(const InputEvent& ev) override {
        if (ev.click(Btn::A)) {
            _axis = (_axis + 1) % 3;
            clearHold();
            return true;
        }
        if (ev.click(Btn::B)) {
            _holdOn = !_holdOn;
            clearHold();
            return true;
        }
        return false;
    }

    const char* hintA() const override { return "A axis"; }
    const char* hintB() const override { return _holdOn ? "B live" : "B peak hold"; }

    // -------------------------------------------------------------------------
    void onDraw(ui::Canvas& c) override {
        if (_phase == kMeasuring) {
            c.textAt(c.w() / 2, 50, "MEASURING", ui::theme::kCyan,
                     &fonts::FreeSansBold12pt7b, middle_center);
            c.textAt(c.w() / 2, 74, "checking what the sensor delivers",
                     ui::theme::kFaint, &fonts::Font0, middle_center);
            if (_measuredHz > 0.0f)
                c.textf(c.w() / 2, 92, ui::theme::kDim, &fonts::Font0, middle_center,
                        "last time: %.0f Hz", _measuredHz);
            return;
        }

        const float nyquist = _rateHz * 0.5f;

        c.textf(6, 20, ui::theme::kCyan, &fonts::Font0, middle_left, "%s AXIS",
                axisName(_axis));
        c.textf(234, 20, ui::theme::kFaint, &fonts::Font0, middle_right,
                "0-%.0f Hz   %.1f Hz bins", nyquist, binHz());

        if (_peakMg < 1.0f) {
            c.textAt(6, 40, "quiet", ui::theme::kDim, &fonts::FreeSansBold12pt7b,
                     middle_left);
            c.textAt(110, 42, "hold it against the machine", ui::theme::kFaint,
                     &fonts::Font0, middle_left);
        } else {
            c.textf(6, 40, ui::theme::kAccent, &fonts::FreeSansBold12pt7b, middle_left,
                    "%.1f Hz", _peakHz);
            c.textf(108, 36, ui::theme::kText, &fonts::Font0, middle_left, "%.0f mg",
                    _peakMg);
            // A turning part shakes once per revolution, so the dominant
            // frequency of a motor or fan is its speed. The app works as a
            // contact tachometer, with no reflector and no line of sight.
            c.textf(108, 48, ui::theme::kCyan, &fonts::Font0, middle_left,
                    "%.0f rpm", _peakHz * 60.0f);
            // Flag a peak in the top tenth of the band. Energy above Nyquist
            // folds down and looks like a real peak.
            if (_peakHz > nyquist * 0.9f)
                c.textAt(234, 42, "at the limit", ui::theme::kWarn, &fonts::Font0,
                         middle_right);
        }

        drawSpectrum(c, 4, 52, c.w() - 8, 48);

        // Frequency ruler, in whole divisions of the measured band.
        const int   x0 = 5, w = c.w() - 10;
        const float step = (nyquist > 120.0f) ? 50.0f : 10.0f;
        for (float f = 0.0f; f <= nyquist + 0.1f; f += step) {
            const int x = x0 + static_cast<int>(f / nyquist * w);
            c.drawFastVLine(x, 100, 3, ui::theme::kLine);
            // The top of the band lands near the last column. Clamp the label,
            // so a centred one stays on the panel.
            const int lx = (x > c.w() - 14) ? c.w() - 14 : x;
            c.textf(lx, 108, ui::theme::kFaint, &fonts::Font0, middle_center,
                    "%.0f", f);
        }

        c.textf(6, 118, ui::theme::kDim, &fonts::Font0, middle_left,
                "rms  X %.0f  Y %.0f  Z %.0f mg", _rms[0], _rms[1], _rms[2]);
        // When the sensor delivers less than the requested rate, show the rate
        // the frequency axis is built on.
        if (_rateHz < _want)
            c.textf(234, 118, ui::theme::kWarn, &fonts::Font0, middle_right,
                    "%u Hz only", static_cast<unsigned>(_rateHz));
        else if (_dropped)
            c.textf(234, 118, ui::theme::kFaint, &fonts::Font0, middle_right,
                    "%u retries", static_cast<unsigned>(_dropped));
    }

private:
    float binHz() const { return _rateHz / static_cast<float>(_n); }

    void beginMeasure() {
        _phase      = kMeasuring;
        _count      = 0;
        _phaseStart = millis();
    }

    /// Sets the rate from the sample count, then sizes the block, the gap test
    /// and the deadline from it. The register write can fail, so the count
    /// decides the rate.
    void finishMeasure() {
        const float seen = _count * 1000.0f / static_cast<float>(kMeasureMs);
        _measuredHz = seen;

        // Snap to a rate the part can produce. The sensor's clock is accurate
        // and the count is coarse, so the count only picks between rates.
        const uint16_t opts[] = {100, 200, 400, 800};
        float          err    = 1e9f;
        for (const uint16_t o : opts) {
            const float e = std::fabs(seen - static_cast<float>(o));
            if (e < err) { err = e; _rateHz = o; }
        }

        // 128 samples at 200 Hz and above, 64 below. A block lasts 0.32 s at
        // 400 Hz and 0.64 s at 100 or 200 Hz.
        _n     = (_rateHz >= 200) ? 128 : 64;
        _gapUs = static_cast<uint32_t>(kGapFactor * 1000000.0f / _rateHz);

        uint32_t block = static_cast<uint32_t>(1000.0f * _n / _rateHz);
        _deadlineMs    = block * 5 / 2;
        if (_deadlineMs > kMaxHoldMs) _deadlineMs = kMaxHoldMs;

        clearHold();
        beginFill(millis());
    }

    void beginFill(uint32_t now) {
        _phase      = kFilling;
        _count      = 0;
        _phaseStart = now;
    }

    /// Gives up a block that missed its deadline and measures the rate again.
    /// After three in a row it asks the sensor for a slower rate.
    void abandon() {
        ++_stall;
        if (_stall >= 3) {
            _stall = 0;
            _want  = (_want > 200) ? 200 : 100;
            services().imu().setSampleRate(_want);
        }
        beginMeasure();
    }

    void clearHold() {
        for (int i = 0; i < kMaxBins; ++i) _hold[i] = 0.0f;
    }

    void analyse() {
        // Gravity is 1 g of DC and would dwarf every other bin, so subtract
        // the mean before the window.
        const int n = _n, bins = n / 2;
        float mean = 0.0f;
        for (int i = 0; i < n; ++i) mean += _buf[_axis][i];
        mean /= static_cast<float>(n);

        for (int i = 0; i < n; ++i) {
            _re[i] = (_buf[_axis][i] - mean) * hannWindow(i, n);
            _im[i] = 0.0f;
        }
        fftRadix2(_re, _im, n);
        magnitudeDb(_re, _im, n, _magDb);

        // Times a thousand, for milli-g.
        const float scale = hannAmplitudeScale(n) * 1000.0f;
        for (int k = 0; k < bins; ++k) {
            _amp[k] = std::sqrt(_re[k] * _re[k] + _im[k] * _im[k]) * scale;
            if (_amp[k] > _hold[k]) _hold[k] = _amp[k];
        }

        const int pk = peakBin(_magDb, bins, kFirstBin);
        _peakHz = peakFrequency(_magDb, bins, kFirstBin, binHz());
        _peakMg = (pk >= 0 && pk < bins) ? _amp[pk] : 0.0f;

        for (int a = 0; a < 3; ++a) {
            float m = 0.0f;
            for (int i = 0; i < n; ++i) m += _buf[a][i];
            m /= static_cast<float>(n);
            float sum = 0.0f;
            for (int i = 0; i < n; ++i) {
                const float v = _buf[a][i] - m;
                sum += v * v;
            }
            _rms[a] = std::sqrt(sum / static_cast<float>(n)) * 1000.0f;
        }
    }

    void drawSpectrum(ui::Canvas& c, int x0, int y0, int w, int h) {
        c.drawFastHLine(x0, y0 + h, w, ui::theme::kLine);

        // Floor the auto-range at 5 mg. Without it, a still machine fills the
        // plot with its noise floor.
        const int bins = _n / 2;
        float     full = _peakMg;
        for (int k = 0; k < bins; ++k)
            if (_holdOn && _hold[k] > full) full = _hold[k];
        if (full < 5.0f) full = 5.0f;

        for (int px = 0; px < w; ++px) {
            int b0 = px * bins / w;
            int b1 = (px + 1) * bins / w;
            if (b1 <= b0) b1 = b0 + 1;

            float live = 0.0f, held = 0.0f;
            for (int b = b0; b < b1 && b < bins; ++b) {
                if (b < kFirstBin) continue;
                if (_amp[b] > live) live = _amp[b];
                if (_hold[b] > held) held = _hold[b];
            }
            const int bar = static_cast<int>(live / full * h);
            if (bar > 0)
                c.drawFastVLine(x0 + px, y0 + h - bar, bar, ui::theme::kCyan);
            if (_holdOn) {
                const int hb = static_cast<int>(held / full * h);
                if (hb > 0) c.drawPixel(x0 + px, y0 + h - hb, ui::theme::kAccent);
            }
        }

        c.textf(x0 + w - 2, y0 + 6, ui::theme::kFaint, &fonts::Font0, middle_right,
                "%.0f mg", full);
    }

    // -- state ----------------------------------------------------------------
    float _buf[3][kMaxN]{};
    float _re[kMaxN]{}, _im[kMaxN]{};
    float _amp[kMaxBins]{}, _magDb[kMaxBins]{}, _hold[kMaxBins]{};

    enum Phase : uint8_t { kMeasuring, kFilling, kShowing };
    Phase    _phase      = kMeasuring;
    int      _count      = 0;
    int      _n          = 128;
    uint32_t _phaseStart = 0;
    uint32_t _deadlineMs = kMaxHoldMs;
    uint32_t _prevUs     = 0;
    uint32_t _gapUs      = 4375;
    uint32_t _showUntil  = 0;
    uint32_t _dropped    = 0;
    uint8_t  _stall      = 0;

    uint16_t _want       = 400;   ///< the rate asked of the sensor
    float    _measuredHz = 0.0f;  ///< the rate the last count measured
    uint16_t _rateHz     = 100;
    int      _axis   = 2;      ///< Z, the face pressed against a surface
    bool     _holdOn = false;

    float _peakHz = 0.0f;
    float _peakMg = 0.0f;
    float _rms[3]{};
};

}  // namespace

SD_REGISTER_APP(VibrationApp, kInfo)

}  // namespace sd
