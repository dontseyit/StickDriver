// -----------------------------------------------------------------------------
//  ANALYSER: spectrum, waterfall and sound level from the microphone.
//
//    SPECTRUM   1024-point FFT on a log frequency axis, with peak hold and an
//               interpolated peak-frequency readout. Point it at a buzzing
//               printer frame or drone arm and read the number.
//    WATERFALL  The spectrum over time. It shows whether a sound is steady,
//               drifting or intermittent.
//    LEVEL      A- and Z-weighted level with peak and min hold. It also shows
//               the mic diagnostics, the raw sample peak and a clipping flag.
//
//  Levels are dBFS plus an offset, and the app shows SPL once the offset is
//  set. A+B opens a dial: enter what a reference meter reads, and the app
//  stores the difference in services/Calibration.h. Every app that reads the
//  microphone uses that offset. CALIBRATION, in SYSTEM, sets the same offset.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "core/Psram.h"
#include "core/AppManager.h"
#include "mathx/Spectrum.h"
#include "services/Calibration.h"
#include "services/ServiceHub.h"
#include "services/Settings.h"
#include "ui/Widgets.h"

#include <M5Unified.h>

#include <cstdio>
#include <cstring>

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "analyser",
    .title    = "ANALYSER",
    .subtitle = "spectrum, waterfall, dBA",
    .group    = "MEASURE",
    .parent   = "audio",
    .needs    = Cap::Display | Cap::Mic,
    .rotation = 1,
    .tickHz   = 200,
    .drawHz   = 20,
    .accent   = ui::theme::kCyan,
    .what     = "Live audio spectrum, waterfall and weighted level. Also the microphone's diagnostic.",
    .how      = "A resets the holds, hold A swaps A and Z weighting. B cycles the views. A+B calibrates.",
    .care     = "It shows raw sample counts and clipping, so a quiet room and a dead mic differ.",
};

constexpr uint32_t kFs    = 16000;
constexpr int      kN     = 1024;          // 15.6 Hz bins, 64 ms frames
constexpr int      kBins  = kN / 2;
constexpr float    kBinHz = static_cast<float>(kFs) / kN;

constexpr float kFreqLo = 40.0f;    // log axis limits
constexpr float kFreqHi = 8000.0f;
constexpr int   kFirstBin = 3;      // skip DC and the drift bins

constexpr int kFallRows = 76;
constexpr int kFallCols = 240;

enum View : uint8_t { kSpectrum = 0, kWaterfall, kLevel, kCal, kViewCount };

class AnalyserApp : public App {
public:
    void onStart() override {
        _fall = bigAlloc<uint8_t>(kFallRows * kFallCols);
        if (_fall) std::memset(_fall, 0, kFallRows * kFallCols);

        Settings s(kInfo.id, true);
        // The app keeps only the dial position. The offset is in Calibration.
        _calRef  = s.getInt("calref", 40);
        _weightA   = s.getBool("wa", true);

        buildAxis();
        resetHold();
        services().mic().begin(kFs, /*magnification*/ 1);
    }

    void onStop() override {
        bigFree(_fall);
        _fall = nullptr;
        Settings s(kInfo.id, false);
        s.putInt("calref", _calRef);
        s.putBool("wa", _weightA);
    }

    bool onEvent(const InputEvent& ev) override {
        if (_view == kCal) {
            // The dial takes the reading a phone or meter shows, and the app
            // works out the offset. Dialling the offset itself could take about
            // 95 presses.
            const bool up = ev.click(Btn::A) ||
                            (ev.type == EvType::Repeat && ev.btn == Btn::A);
            const bool down = ev.click(Btn::B) ||
                              (ev.type == EvType::Repeat && ev.btn == Btn::B);
            if (up)   { _calRef = (_calRef < 140) ? _calRef + 1 : 140; return true; }
            if (down) { _calRef = (_calRef > 0) ? _calRef - 1 : 0; return true; }

            if (ev.type == EvType::Menu) {
                // Apply against the raw level, never the already-offset one.
                calibration().set(CalId::MicOffsetDb,
                                  static_cast<float>(_calRef) - _levelDb);
                _view      = kLevel;
                apps().toast("calibrated", ui::theme::kOk, 1500);
                return true;
            }
            if (ev.type == EvType::Back) { _view = kLevel; return true; }
            return true;
        }

        if (ev.click(Btn::B)) {
            _view = static_cast<View>((_view + 1) % (kViewCount - 1));  // kCal is modal
            return true;
        }
        if (ev.click(Btn::A))     { resetHold(); return true; }
        if (ev.longPress(Btn::A)) { _weightA = !_weightA; return true; }
        if (ev.type == EvType::Menu) {
            // Start the dial at the shown value to keep the presses few.
            if (!calibrated()) {
                _calRef = static_cast<int32_t>(displayLevel() + 0.5f);
                if (_calRef < 0) _calRef = 0;
                if (_calRef > 140) _calRef = 140;
            }
            _view = kCal;
            return true;
        }
        return false;
    }

    void onTick(uint32_t) override {
        auto& mic = services().mic();
        if (!mic.available()) return;

        // Keep two frames in flight. With one, the mic idles during the FFT and
        // the level meter misses peaks in the gap.
        while (_inflight < 2) {
            if (!mic.queue(_frame[_fillIdx], kN)) break;
            _fillIdx = 1 - _fillIdx;
            ++_inflight;
        }

        // The queue is FIFO, so the oldest outstanding buffer finished first.
        if (_inflight > 0 && mic.recording() < _inflight) {
            analyseFrame(_frame[_doneIdx]);
            _doneIdx = 1 - _doneIdx;
            --_inflight;
        }
    }

    void onDraw(ui::Canvas& c) override {
        switch (_view) {
            case kWaterfall: drawWaterfall(c); break;
            case kLevel:     drawLevel(c);     break;
            case kCal:       drawCal(c);       break;
            default:         drawSpectrum(c);  break;
        }
    }

    const char* hintA() const override {
        return (_view == kCal) ? "A +1" : "A reset  hold A/Z";
    }
    const char* hintB() const override {
        return (_view == kCal) ? "B -1   A+B apply" : "B view  A+B cal";
    }
    const char* badge() const override { return _weightA ? "dBA" : "dBZ"; }
    uint16_t badgeColour() const override { return ui::theme::kCyan; }

private:
    // -- capture and analysis ------------------------------------------------
    void analyseFrame(const int16_t* frame) {
        double sumSq = 0.0;

        for (int i = 0; i < kN; ++i) {
            const int16_t v = frame[i];
            const float f = v * (1.0f / 32768.0f);
            sumSq += static_cast<double>(f) * f;
            _re[i] = f * hannWindow(i, kN);
            _im[i] = 0.0f;
        }
        const int rawPeak = peakAbs(frame, kN);
        _rawPeak = static_cast<int16_t>(rawPeak > INT16_MAX ? INT16_MAX : rawPeak);
        _clipped = rawPeak >= 32000;

        fftRadix2(_re, _im, kN);
        magnitudeDb(_re, _im, kN, _mag);

        // Take the RMS in the time domain. Summing the windowed spectrum
        // over-reads broadband noise by ~1.8 dB (Hann noise bandwidth 1.5 bins).
        _rmsDb = (sumSq > 1e-18)
                     ? static_cast<float>(10.0 * std::log10(sumSq / kN))
                     : -120.0f;

        // The A-weighting correction is a ratio of spectral sums, so window
        // terms cancel.
        _aCorrDb = aWeightCorrectionDb(_mag, kBins, kFirstBin, kBinHz);
        _levelDb = _weightA ? (_rmsDb + _aCorrDb) : _rmsDb;

        if (_levelDb > _peakHold) _peakHold = _levelDb;
        if (_levelDb < _minHold)  _minHold  = _levelDb;

        _peakHz = peakFrequency(_mag, kBins, kFirstBin, kBinHz);
        for (int i = 0; i < kBins; ++i) {
            if (_mag[i] > _magHold[i]) _magHold[i] = _mag[i];
        }
        pushWaterfall();
    }

    void resetHold() {
        _peakHold = -200.0f;
        _minHold  = 200.0f;
        for (int i = 0; i < kBins; ++i) _magHold[i] = -200.0f;
    }

    // -- log frequency axis --------------------------------------------------
    /// Precomputes the bin each screen column reads. The log axis gives every
    /// decade the same width. On a linear axis, 40 to 400 Hz would fill about
    /// 11 of the 240 columns.
    void buildAxis() {
        const float lo = std::log10(kFreqLo);
        const float hi = std::log10(kFreqHi);
        for (int x = 0; x < kFallCols; ++x) {
            const float f = std::pow(10.0f, lo + (hi - lo) * x / (kFallCols - 1));
            int b = static_cast<int>(f / kBinHz + 0.5f);
            if (b < kFirstBin) b = kFirstBin;
            if (b >= kBins) b = kBins - 1;
            _axis[x] = static_cast<uint16_t>(b);
        }
    }

    static uint8_t dbToByte(float db) {
        float v = (db + 90.0f) * (255.0f / 90.0f);  // -90..0 dBFS
        if (v < 0.0f) v = 0.0f;
        if (v > 255.0f) v = 255.0f;
        return static_cast<uint8_t>(v);
    }

    void pushWaterfall() {
        if (!_fall) return;
        _fallHead = (_fallHead + kFallRows - 1) % kFallRows;
        uint8_t* row = &_fall[_fallHead * kFallCols];
        for (int x = 0; x < kFallCols; ++x) row[x] = dbToByte(_mag[_axis[x]]);
    }

    static uint16_t heat(uint8_t v) {
        // Black -> blue -> cyan -> green -> yellow -> red.
        if (v < 51)  return ui::rgb(0, 0, static_cast<uint8_t>(v * 5));
        if (v < 102) return ui::rgb(0, static_cast<uint8_t>((v - 51) * 5), 255);
        if (v < 153) return ui::rgb(0, 255, static_cast<uint8_t>(255 - (v - 102) * 5));
        if (v < 204) return ui::rgb(static_cast<uint8_t>((v - 153) * 5), 255, 0);
        return ui::rgb(255, static_cast<uint8_t>(255 - (v - 204) * 5), 0);
    }

    // -- drawing -------------------------------------------------------------
    void drawFreqAxis(ui::Canvas& c, int y) {
        struct Tick { float hz; const char* label; };
        static const Tick ticks[] = {{50, "50"},   {100, "100"}, {300, "300"},
                                     {1000, "1k"}, {3000, "3k"}, {8000, "8k"}};
        const float lo = std::log10(kFreqLo), hi = std::log10(kFreqHi);
        for (const auto& t : ticks) {
            const int x = static_cast<int>((std::log10(t.hz) - lo) / (hi - lo) *
                                           (c.w() - 1));
            c.drawFastVLine(x, y - 2, 2, ui::theme::kLine);
            // A tick on an edge column hangs its centred label off the panel.
            const int lx = (x > c.w() - 12) ? c.w() - 12 : (x < 10 ? 10 : x);
            c.textAt(lx, y + 4, t.label, ui::theme::kFaint, &fonts::Font0,
                     middle_center);
        }
    }

    void drawSpectrum(ui::Canvas& c) {
        const int top = ui::theme::kBarH + 14;
        const int bot = c.h() - ui::theme::kFootH - 10;
        const int h   = bot - top;

        c.textf(4, ui::theme::kBarH + 6, ui::theme::kAccent, &fonts::Font0, middle_left,
                "peak %.0f Hz", static_cast<double>(_peakHz));
        c.textf(c.w() - 4, ui::theme::kBarH + 6, ui::theme::kDim, &fonts::Font0,
                middle_right, "%.0f %s%s", static_cast<double>(displayLevel()),
                unitLabel(), calibrated() ? "" : "~");

        for (int x = 0; x < c.w(); ++x) {
            const int   b  = _axis[x];
            const float db = _mag[b];
            int         v  = static_cast<int>((db + 90.0f) / 90.0f * h);
            if (v < 0) v = 0;
            if (v > h) v = h;
            c.drawFastVLine(x, bot - v, v, ui::theme::kCyan);

            int p = static_cast<int>((_magHold[b] + 90.0f) / 90.0f * h);
            if (p < 0) p = 0;
            if (p > h) p = h;
            if (p > 0) c.drawPixel(x, bot - p, ui::theme::kAccent);
        }
        c.drawFastHLine(0, bot, c.w(), ui::theme::kLine);
        drawFreqAxis(c, bot);
    }

    void drawWaterfall(ui::Canvas& c) {
        const int top = ui::theme::kBarH + 2;
        if (!_fall) return;
        for (int r = 0; r < kFallRows; ++r) {
            const uint8_t* row = &_fall[((_fallHead + r) % kFallRows) * kFallCols];
            const int      y   = top + r;
            if (y >= c.h() - ui::theme::kFootH - 10) break;
            for (int x = 0; x < c.w(); ++x) c.drawPixel(x, y, heat(row[x]));
        }
        const int axisY = c.h() - ui::theme::kFootH - 8;
        c.drawFastHLine(0, axisY, c.w(), ui::theme::kLine);
        drawFreqAxis(c, axisY);
        c.textf(4, top + 5, ui::theme::kText, &fonts::Font0, middle_left,
                "%.0f Hz", static_cast<double>(_peakHz));
    }

    void drawLevel(ui::Canvas& c) {
        const int top = ui::theme::kBarH + 4;

        // The large number is the calibrated level. dBFS sits below with the
        // diagnostics.
        c.textf(c.w() / 2, top + 24, _clipped ? ui::theme::kErr : ui::theme::kText,
                &fonts::FreeSansBold24pt7b, middle_center, "%.0f",
                static_cast<double>(displayLevel()));

        c.textAt(c.w() / 2, top + 48, unitLabel(), ui::theme::kCyan, &fonts::Font0,
                 middle_center);
        if (!calibrated()) {
            c.textAt(c.w() - 4, top + 48, "approx", ui::theme::kWarn, &fonts::Font0,
                     middle_right);
        }

        c.textf(6, top + 62, ui::theme::kDim, &fonts::Font0, middle_left,
                "peak %.0f   min %.0f   flat %.0f",
                static_cast<double>(_peakHold + offset()),
                static_cast<double>(_minHold + offset()),
                static_cast<double>(_rmsDb + offset()));

        // Microphone diagnostics. A dead mic reads a raw peak of zero.
        c.rule(top + 72, ui::theme::kLine, 4);
        c.textf(6, top + 82, ui::theme::kFaint, &fonts::Font0, middle_left,
                "%.1f dBFS   A-weight %+.1f dB", static_cast<double>(_levelDb),
                static_cast<double>(_aCorrDb));
        c.textf(6, top + 94, _rawPeak ? ui::theme::kOk : ui::theme::kErr,
                &fonts::Font0, middle_left, "raw peak %5d / 32767",
                static_cast<int>(_rawPeak));
        if (_clipped) {
            c.textAt(c.w() - 4, top + 94, "CLIPPING", ui::theme::kErr, &fonts::Font0,
                     middle_right);
        }
    }

    void drawCal(ui::Canvas& c) {
        const int top = ui::theme::kBarH + 4;
        c.textAt(c.w() / 2, top + 6, "WHAT DOES THE PHONE SAY?", ui::theme::kAccent,
                 &fonts::Font0, middle_center);

        c.textf(c.w() / 2, top + 32, ui::theme::kText, &fonts::FreeSansBold18pt7b,
                middle_center, "%d", static_cast<int>(_calRef));
        c.textAt(c.w() / 2, top + 52, _weightA ? "dB SPL(A)" : "dB SPL",
                 ui::theme::kCyan, &fonts::Font0, middle_center);

        c.rule(top + 60, ui::theme::kLine, 8);
        c.textf(c.w() / 2, top + 70, ui::theme::kDim, &fonts::Font0, middle_center,
                "measuring %.1f dBFS", static_cast<double>(_levelDb));
        c.textf(c.w() / 2, top + 82, ui::theme::kFaint, &fonts::Font0, middle_center,
                "offset would be %+.0f dB",
                static_cast<double>(static_cast<float>(_calRef) - _levelDb));
        c.textAt(c.w() / 2, top + 94, "A+B to apply", ui::theme::kOk, &fonts::Font0,
                 middle_center);
    }

    /// True once the mic offset is set. See micCalibrated().
    static bool calibrated() { return micCalibrated(); }

    static float offset() { return calibration().value(CalId::MicOffsetDb); }
    float displayLevel() const { return _levelDb + offset(); }
    const char* unitLabel() const { return _weightA ? "dB SPL(A)" : "dB SPL"; }

    int16_t  _frame[2][kN]{};
    float    _re[kN]{}, _im[kN]{};
    float    _mag[kBins]{}, _magHold[kBins]{};
    uint16_t _axis[kFallCols]{};

    uint8_t* _fall     = nullptr;
    int      _fallHead = 0;

    float   _levelDb  = -120.0f;
    float   _rmsDb    = -120.0f;
    float   _peakHold = -200.0f;
    float   _minHold  = 200.0f;
    float   _peakHz   = 0.0f;
    float   _aCorrDb   = 0.0f;
    int32_t _calRef    = 40;
    int16_t _rawPeak   = 0;

    View _view    = kSpectrum;
    int  _fillIdx  = 0;
    int  _doneIdx  = 0;
    int  _inflight = 0;
    bool _clipped = false;
    bool _weightA = true;
};

}  // namespace

SD_REGISTER_APP(AnalyserApp, kInfo)

}  // namespace sd
