// -----------------------------------------------------------------------------
//  CALIBRATION: the constants this device has to be told.
//
//  An absolute reading rests on a constant that comes from outside the device.
//  The microphone reads decibels below full scale, and nothing on the board
//  says how loud full scale is. services/Calibration.h holds one value per
//  sensor, and every app that needs an absolute number reads it there.
//
//  The microphone page shows a live level beside a dial. The level is
//  aWeightedBandSum() over the third-octave bands of mathx/RoomBands.h, from a
//  2048-point transform. ANALYSER has a dial of its own that sets the same
//  offset against its own level, and the store keeps the value applied last.
//
//  The speaker test is a page of this app because the microphone and the
//  speaker cannot both be on. They share the I2S clock pins and their ES8311
//  setups conflict, so ServiceHub::expandImplied drops Cap::Speaker whenever
//  Cap::Mic is wanted. An app that held Cap::Mic would lose every speaker
//  request with no error. This app declares only the display, and each page
//  requests the part it needs.
//
//  The IMU is never claimed, so it is powered down here. A noise heard on the
//  speaker page therefore does not come from it.
//
//  The app names SYSTEM as its parent. SYSTEM's SETTINGS page lists it, and
//  the launcher skips it. To add a sensor, add a row to the table in
//  Calibration.cpp and an entry in CalId. Only a value that needs a live
//  instrument on screen needs code here.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "core/Psram.h"
#include "core/AppManager.h"
#include "mathx/RoomBands.h"
#include "mathx/Spectrum.h"
#include "services/Calibration.h"
#include "services/ServiceHub.h"
#include "ui/Widgets.h"

#include <M5Unified.h>

#include <cstdio>

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "calib",
    .title    = "CALIBRATION",
    .subtitle = "what the sensors were told",
    .group    = "SYS",
    .parent   = "sysinfo",
    // Display only; mic and speaker are taken per page. See the header.
    .needs    = caps(Cap::Display),
    .rotation = 1,
    .tickHz   = 50,
    .drawHz   = 12,
    .accent   = ui::theme::kCyan,
    .what     = "Every constant this device had to be told, in one place - and a speaker test for isolating a noise.",
    .how      = "B moves, A opens. On a value: A and B adjust, A+B applies, hold A resets.",
    .care     = "The microphone needs a reference meter beside it. A phone app is worth far more than nothing.",
};

constexpr uint32_t kFs = 16000;

enum Screen : uint8_t { kList, kDetail, kAudio };

/// The speaker sits after the calibration constants, as one more row.
constexpr int kAudioRow = kCalCount;
constexpr int kListRows = kCalCount + 1;

/// Rows on the speaker page, in the order to try them.
enum ARow : int { kASpeaker = 0, kAVolume, kAOutput, kAFreq, kAQuiet, kARowCount };

constexpr const char* kOutputName[3] = {"silence", "tone", "beeps"};

/// Spans the driver's response: 250 Hz should rattle, 4 kHz should be clean.
/// The top two are the frequencies M5Stack's speaker example uses.
constexpr float    kFreqs[5]  = {250.0f, 1000.0f, 2000.0f, 4000.0f, 7000.0f};
constexpr int      kFreqCount = 5;
constexpr uint32_t kQuietMs   = 3000;

}  // namespace

// -----------------------------------------------------------------------------
class CalibrationApp : public App {
public:
    void onStart() override {
        _block[0] = bigAlloc<int16_t>(kRoomFft);
        _block[1] = bigAlloc<int16_t>(kRoomFft);
        _re       = bigAlloc<float>(kRoomFft);
        _im       = bigAlloc<float>(kRoomFft);
        _bands    = bigAlloc<float>(kRoomBands);
        _ok       = _block[0] && _block[1] && _re && _im && _bands;

        // The mic starts on its own page, so the speaker page can have the codec.
        _list.setCount(kListRows);
        _audio.setCount(kARowCount);
    }

    void onStop() override {
        services().audio().stop();
        drainMic();
        apps().requestCaps(0);
        for (void* p : {static_cast<void*>(_block[0]), static_cast<void*>(_block[1]),
                        static_cast<void*>(_re), static_cast<void*>(_im),
                        static_cast<void*>(_bands)}) {
            bigFree(p);
        }
        _block[0] = _block[1] = nullptr;
        _re = _im = _bands = nullptr;
    }

    // -- input ---------------------------------------------------------------
    bool onEvent(const InputEvent& ev) override {
        if (_screen == kList) {
            const auto act = _list.handle(ev);
            if (act == ui::ListMenu::Action::Opened) {
                const int sel = _list.selected();
                if (sel == kAudioRow) openAudio();
                else                  open(static_cast<CalId>(sel));
            }
            return act != ui::ListMenu::Action::None;
        }

        if (ev.type == EvType::Back) { leave(); return true; }

        if (_screen == kAudio) return audioEvent(ev);

        const CalSpec& sp = calibration().spec(_id);

        if (ev.longPress(Btn::A)) {
            calibration().clear(_id);
            apps().toast("back to the assumed value", ui::theme::kWarn);
            return true;
        }

        // The mic dials against a reading; everything else steps its own value.
        const bool up = ev.click(Btn::A) ||
                        (ev.type == EvType::Repeat && ev.btn == Btn::A);
        const bool down = ev.click(Btn::B) ||
                          (ev.type == EvType::Repeat && ev.btn == Btn::B);

        if (_id == CalId::MicOffsetDb) {
            // The dial takes the reading the reference meter shows, and the app
            // works out the offset. Dialling the offset itself could take about
            // 95 presses.
            if (up)   { _ref = (_ref < 140) ? _ref + 1 : 140; return true; }
            if (down) { _ref = (_ref > 0) ? _ref - 1 : 0; return true; }
            if (ev.type == EvType::Menu) {
                if (!_haveLevel) {
                    apps().toast("no level yet - wait a moment", ui::theme::kWarn);
                    return true;
                }
                // Apply against the raw level, never the already-offset one.
                calibration().set(CalId::MicOffsetDb,
                                  static_cast<float>(_ref) - _rawDb);
                apps().toast("microphone calibrated", ui::theme::kOk, 1600);
                _screen = kList;
                return true;
            }
            return true;
        }

        if (sp.step > 0.0f) {
            if (up)   { calibration().nudge(_id, +1); return true; }
            if (down) { calibration().nudge(_id, -1); return true; }
        }
        return true;
    }

    void onTick(uint32_t) override {
        // The microphone runs only on its own page. Elsewhere the queue stays
        // empty.
        if (_screen == kDetail && _id == CalId::MicOffsetDb) { pump(); return; }

        if (_screen == kAudio && _output == 2 && _speakerOn) {
            const uint32_t now = millis();
            if (now - _lastBeep < 500) return;
            _lastBeep = now;
            services().audio().beep(kFreqs[_freqIdx], 120);
        }
    }

    void onDraw(ui::Canvas& c) override {
        switch (_screen) {
            case kDetail: drawDetail(c); break;
            case kAudio:  drawAudio(c);  break;
            default:      drawList(c);   break;
        }
    }

    const char* hintA() const override {
        if (_screen == kList)  return "A open";
        if (_screen == kAudio) return "A change";
        if (_id == CalId::MicOffsetDb) return "A +1   A+B apply";
        return calibration().spec(_id).step > 0.0f ? "A up  hold A reset"
                                                   : "hold A reset";
    }
    const char* hintB() const override {
        if (_screen == kList)  return "B next   hold B back";
        if (_screen == kAudio) return "B next   hold B back";
        if (_id == CalId::MicOffsetDb) return "B -1   hold B back";
        return calibration().spec(_id).step > 0.0f ? "B down  hold B back"
                                                   : "hold B back";
    }
    const char* badge() const override {
        // The speaker page shows codec power. The other screens count the
        // measured constants.
        if (_screen == kAudio) return _speakerOn ? "SPK" : nullptr;
        static char buf[12];
        std::snprintf(buf, sizeof(buf), "%d/%d", calibration().measuredCount(),
                      kCalCount);
        return buf;
    }
    uint16_t badgeColour() const override {
        if (_screen == kAudio) return ui::theme::kOk;
        return (calibration().measuredCount() == kCalCount) ? ui::theme::kOk
                                                            : ui::theme::kDim;
    }

private:
    /// Returns to the list and releases the part this page took.
    void leave() {
        if (_screen == kAudio) {
            services().audio().stop();
            _speakerOn = false;
        } else if (_id == CalId::MicOffsetDb) {
            drainMic();
        }
        apps().requestCaps(0);
        _screen = kList;
    }

    // -- the speaker page ----------------------------------------------------
    void openAudio() {
        _screen    = kAudio;
        _speakerOn = false;
        _output    = 0;
        // Drop what the mic page queued, because the codec cannot serve both.
        drainMic();
        apps().requestCaps(0);
    }

    bool audioEvent(const InputEvent& ev) {
        if (ev.click(Btn::B) || (ev.type == EvType::Repeat && ev.btn == Btn::B)) {
            _audio.next();
            return true;
        }
        if (!(ev.click(Btn::A) ||
              (ev.type == EvType::Repeat && ev.btn == Btn::A))) {
            return true;
        }
        switch (_audio.selected()) {
            case kASpeaker: setSpeaker(!_speakerOn); break;
            case kAVolume:  bumpVolume(); break;
            case kAOutput:  setOutput((_output + 1) % 3); break;
            case kAFreq:
                _freqIdx = (_freqIdx + 1) % kFreqCount;
                if (_output == 1) restartTone();
                break;
            default:
                // The panel keeps its last frame and SPI goes quiet. Noise that
                // stops here was the display coupling into the audio.
                apps().toast("listening - display frozen", ui::theme::kWarn, 900);
                apps().suspendDrawing(kQuietMs);
                break;
        }
        return true;
    }

    void setSpeaker(bool on) {
        _speakerOn = on;
        if (on) {
            apps().requestCaps(caps(Cap::Speaker));
            services().audio().setVolumeRaw(_volume);
            setOutput(_output);
        } else {
            services().audio().stop();
            apps().requestCaps(0);
        }
    }

    void bumpVolume() {
        // The steps are coarse. Gain is quadratic, so the top half of the
        // range matters most.
        _volume = static_cast<uint8_t>(_volume + 16);
        if (_volume > AudioService::kSafeMaxVolume) _volume = 16;
        services().audio().setVolumeRaw(_volume);
        if (_output == 1) restartTone();
    }

    void setOutput(int mode) {
        _output = mode;
        if (!_speakerOn) return;
        services().audio().stop();
        if (mode == 1) restartTone();
    }

    void restartTone() {
        auto& a = services().audio();
        a.stop();  // hold() ignores a repeat of the same note, so clear it first
        a.hold(kFreqs[_freqIdx]);
    }

    void open(CalId id) {
        _id     = id;
        _screen = kDetail;
        if (id == CalId::MicOffsetDb) {
            // The mic is taken per page, so the speaker page can have the
            // codec. Gain stays at unity. Digital magnification multiplies
            // after the converter, so it adds no signal-to-noise and hides an
            // offset in the number.
            apps().requestCaps(caps(Cap::Mic));
            services().mic().begin(kFs, /*magnification*/ 1);
            // Start the dial at the level the current offset gives, to keep
            // the presses few.
            _ref       = _haveLevel ? static_cast<int32_t>(splDb() + 0.5f) : 40;
            _haveLevel = false;
            _frames    = 0;
        }
    }

    // -- the live level ------------------------------------------------------
    void drainMic() {
        auto&          mic   = services().mic();
        const uint32_t until = millis() + 400;
        while (mic.recording() > 0 && static_cast<int32_t>(millis() - until) < 0) {
            delay(5);
        }
        _pump.reset();
    }

    void pump() {
        if (!_ok || !services().mic().available()) return;
        const int done = _pump.ready(services().mic(), _block, kRoomFft);
        if (done < 0) return;

        const int16_t* src = _block[done];
        for (int i = 0; i < kRoomFft; ++i) {
            _re[i] = (src[i] * (1.0f / 32768.0f)) * hannWindow(i, kRoomFft);
            _im[i] = 0.0f;
        }
        fftRadix2(_re, _im, kRoomFft);
        roomBandLevels(_re, _im, kRoomFft, static_cast<float>(kFs), _bands);

        const float la = aWeightedBandSum(_bands);
        // Smooth over about a second. A number that flickers by 3 dB cannot
        // be dialled against, and the reference meter averages too.
        _rawDb     = (_frames == 0) ? la : (_rawDb + (la - _rawDb) * 0.2f);
        _haveLevel = true;
        ++_frames;
    }

    float splDb() const { return micSpl(_rawDb); }

    // -- drawing -------------------------------------------------------------
    static void rowProvider(int index, ui::MenuItem& out, void* ctx) {
        (void)ctx;
        out.title = calibration().spec(static_cast<CalId>(index)).name;
    }

    void drawList(ui::Canvas& c) {
        const int top  = ui::theme::kBarH + 2;
        const int rowH = 26;

        for (int i = 0; i < kCalCount; ++i) {
            const CalId    id  = static_cast<CalId>(i);
            const CalSpec& sp  = calibration().spec(id);
            const bool     sel = (i == _list.selected());
            const bool     set = calibration().measured(id);
            const int      y   = top + i * rowH;

            if (sel) {
                c.fillRoundRect(2, y + 1, c.w() - 4, rowH - 2, 3, ui::theme::kSurface);
                c.fillRect(2, y + 1, 3, rowH - 2,
                           set ? ui::theme::kOk : ui::theme::kAccent);
            }
            c.textf(10, y + 8, sel ? ui::theme::kText : ui::theme::kDim,
                    &fonts::Font2, middle_left, "%s", sp.name);
            c.textf(10, y + 19, sel ? ui::theme::kAccent : ui::theme::kFaint,
                    &fonts::Font0, middle_left, "%s", sp.quantity);

            // Show the value with "measured" or "assumed" under it. An assumed
            // 95 dB otherwise looks as authoritative as a measured one.
            c.textf(c.w() - 8, y + 8, set ? ui::theme::kText : ui::theme::kDim,
                    &fonts::Font2, middle_right, "%+.1f %s",
                    static_cast<double>(calibration().value(id)), sp.unit);
            c.textf(c.w() - 8, y + 19, set ? ui::theme::kOk : ui::theme::kWarn,
                    &fonts::Font0, middle_right, "%s", set ? "measured" : "assumed");
        }

        // The speaker is not a constant, so it is drawn as an action.
        {
            const bool sel = (_list.selected() == kAudioRow);
            const int  y   = top + kAudioRow * rowH;
            if (sel) {
                c.fillRoundRect(2, y + 1, c.w() - 4, rowH - 2, 3, ui::theme::kSurface);
                c.fillRect(2, y + 1, 3, rowH - 2, ui::theme::kWarn);
            }
            c.textAt(10, y + 8, "speaker", sel ? ui::theme::kText : ui::theme::kDim,
                     &fonts::Font2, middle_left);
            c.textAt(10, y + 19, "codec, amplifier, panel",
                     sel ? ui::theme::kWarn : ui::theme::kFaint, &fonts::Font0,
                     middle_left);
            c.textAt(c.w() - 8, y + 13, "test",
                     sel ? ui::theme::kText : ui::theme::kDim, &fonts::Font2,
                     middle_right);
        }

        c.textAt(c.w() / 2, top + kListRows * rowH + 8,
                 "assumed is plausible, not measured", ui::theme::kFaint,
                 &fonts::Font0, middle_center);
    }

    /// Draws five rows by hand. ListMenu's 26 px pitch fits only four in
    /// landscape.
    void drawAudio(ui::Canvas& c) {
        // A 19 px pitch from y=24 fits five rows of a 16 px font. The
        // selection bands clear the status bar and the footer hairline at 123.
        constexpr int kPitch = 19;
        const int     top    = 24;

        char val[24];
        for (int i = 0; i < kARowCount; ++i) {
            const int  y   = top + i * kPitch;
            const bool sel = (i == _audio.selected());

            const char* name = "";
            uint16_t    tint = ui::theme::kDim;
            switch (i) {
                case kASpeaker:
                    name = "speaker";
                    std::snprintf(val, sizeof(val), "%s", _speakerOn ? "ON" : "off");
                    tint = _speakerOn ? ui::theme::kOk : ui::theme::kDim;
                    break;
                case kAVolume:
                    name = "volume";
                    std::snprintf(val, sizeof(val), "%u of %u",
                                  static_cast<unsigned>(_volume),
                                  static_cast<unsigned>(AudioService::kSafeMaxVolume));
                    break;
                case kAOutput:
                    name = "playing";
                    std::snprintf(val, sizeof(val), "%s", kOutputName[_output]);
                    tint = (_output == 0) ? ui::theme::kDim : ui::theme::kText;
                    break;
                case kAFreq:
                    name = "pitch";
                    std::snprintf(val, sizeof(val), "%.0f Hz",
                                  static_cast<double>(kFreqs[_freqIdx]));
                    break;
                default:
                    name = "quiet test";
                    std::snprintf(val, sizeof(val), "freeze %us",
                                  static_cast<unsigned>(kQuietMs / 1000u));
                    tint = ui::theme::kCyan;
                    break;
            }

            if (sel) {
                c.fillRoundRect(2, y - 9, c.w() - 4, 18, 3, ui::theme::kSurface);
            }
            c.textAt(10, y, name, sel ? ui::theme::kText : ui::theme::kDim,
                     &fonts::Font2, middle_left);
            c.textAt(c.w() - 8, y, val, sel ? tint : ui::theme::kFaint,
                     &fonts::Font2, middle_right);
        }

        // Nothing else on the board runs, so anything audible is the audio path.
        c.textAt(c.w() / 2, 116, "nothing else here is powered",
                 ui::theme::kFaint, &fonts::Font0, middle_center);
    }

    void drawDetail(ui::Canvas& c) {
        const CalSpec& sp  = calibration().spec(_id);
        const bool     set = calibration().measured(_id);
        int            y   = ui::theme::kBarH + 4;

        c.textf(6, y + 4, ui::theme::kText, &fonts::Font2, middle_left, "%s", sp.name);
        c.textf(c.w() - 6, y + 4, ui::theme::kFaint, &fonts::Font0, middle_right,
                "%s", sp.part);
        y += 16;
        c.rule(y, ui::theme::kLine, 4);
        y += 6;

        if (_id == CalId::MicOffsetDb) { drawMicDetail(c, y, sp, set); return; }

        // The value is large, with its meaning under it.
        c.textf(c.w() / 2, y + 16, set ? ui::theme::kText : ui::theme::kDim,
                &fonts::FreeSansBold12pt7b, middle_center, "%+.1f %s",
                static_cast<double>(calibration().value(_id)), sp.unit);
        y += 38;
        c.textf(c.w() / 2, y, set ? ui::theme::kOk : ui::theme::kWarn, &fonts::Font0,
                middle_center, "%s", set ? "measured" : "assumed");
        y += 12;
        c.textf(c.w() / 2, y, ui::theme::kFaint, &fonts::Font0, middle_center,
                "%s", sp.quantity);
        y += 12;
        if (sp.step > 0.0f) {
            c.textf(c.w() / 2, y, ui::theme::kFaint, &fonts::Font0, middle_center,
                    "steps of %.1f %s, %+.0f to %+.0f",
                    static_cast<double>(sp.step), sp.unit,
                    static_cast<double>(sp.lo), static_cast<double>(sp.hi));
        } else {
            c.textf(c.w() / 2, y, ui::theme::kFaint, &fonts::Font0, middle_center,
                    "set it in %s", sp.where);
        }
    }

    void drawMicDetail(ui::Canvas& c, int y, const CalSpec& sp, bool set) {
        // The level the mic reads now, in dBA. The tilde marks an
        // uncalibrated level.
        c.textAt(6, y + 6, "hearing", ui::theme::kFaint, &fonts::Font0, middle_left);
        if (_haveLevel) {
            c.textf(6, y + 24, set ? ui::theme::kText : ui::theme::kDim,
                    &fonts::FreeSansBold12pt7b, middle_left, "%.0f%s",
                    static_cast<double>(splDb()), set ? "" : "~");
            c.textAt(72, y + 28, "dBA", ui::theme::kFaint, &fonts::Font0, middle_left);
        } else {
            c.textAt(6, y + 24, "...", ui::theme::kDim, &fonts::FreeSansBold12pt7b,
                     middle_left);
        }

        // The number the user dials to match the meter.
        c.textAt(c.w() - 6, y + 6, "meter says", ui::theme::kFaint, &fonts::Font0,
                 middle_right);
        c.textf(c.w() - 6, y + 24, ui::theme::kAccent, &fonts::FreeSansBold12pt7b,
                middle_right, "%d", static_cast<int>(_ref));

        y += 44;
        c.rule(y, ui::theme::kLine, 4);
        y += 8;

        c.textf(6, y, ui::theme::kFaint, &fonts::Font0, middle_left,
                "offset %+.1f %s   %s", static_cast<double>(calibration().value(_id)),
                sp.unit, set ? "measured" : "assumed");
        y += 11;
        c.textAt(6, y, "dial what the meter says, then A+B", ui::theme::kDim,
                 &fonts::Font0, middle_left);
    }

    int16_t* _block[2] = {nullptr, nullptr};
    float*   _re       = nullptr;
    float*   _im       = nullptr;
    float*   _bands    = nullptr;

    ui::ListMenu _list;
    ui::ListMenu _audio;
    Screen       _screen = kList;
    CalId        _id     = CalId::MicOffsetDb;

    // -- the speaker page ----------------------------------------------------
    uint8_t  _volume    = 112;
    int      _output    = 0;
    int      _freqIdx   = 3;   // 4 kHz
    bool     _speakerOn = false;
    uint32_t _lastBeep  = 0;

    /// The number on the reference meter, as dialled.
    int32_t _ref = 40;
    /// Level before the offset. Applying against the offset level would count
    /// the offset twice.
    float    _rawDb     = 0.0f;
    bool     _haveLevel = false;
    uint32_t _frames    = 0;

    MicPump _pump;
    bool _ok         = false;
};

SD_REGISTER_APP(CalibrationApp, kInfo)

}  // namespace sd
