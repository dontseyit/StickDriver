// -----------------------------------------------------------------------------
//  MINES: Minesweeper, aimed by turning the wrist.
//
//  Hold A and turn the device. The cursor moves toward the edge that tips down
//  and stays where it is when A is released. mathx/AimCursor.h holds the maths
//  and the reasons for the gyroscope, the clutch and the position mapping.
//
//  This file holds the button grammar. A tap on A is answered from the cell the
//  cursor was on when the finger landed, because Click arrives only on lift. A
//  hold is the clutch, and its release freezes the cursor just before the lift.
//
//  B-hold is Back in every app, which leaves two gestures for reveal, flag and
//  chord. A press means "act on this cell" and the cell decides the act: a
//  covered cell turns over and a number chords. See Minefield::reveal().
//
//  AimCursor learns the gyro's zero while the device is still and A is up. The
//  app does not read LEVEL's calibration, which would couple a game to another
//  app's NVS record.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "core/AppManager.h"
#include "core/Log.h"
#include "mathx/AimCursor.h"
#include "mathx/Minefield.h"
#include "mathx/Stopwatch.h"
#include "services/ServiceHub.h"
#include "services/Settings.h"
#include "ui/Canvas.h"
#include "ui/Widgets.h"

#include <cstdio>

namespace sd {
namespace {

// -----------------------------------------------------------------------------
//  Geometry. The board takes the whole panel and draws its own header. A 42 px
//  chrome column for a mine count and a clock costs too much of the panel.
//
//  A 15 px cell tiles the panel exactly both ways: 16 x 15 is 240 across, and a
//  15 px header over 8 x 15 is 135 down. An 18 px cell costs nearly half the
//  board: 13 x 6 is 78 cells against 128.
// -----------------------------------------------------------------------------
constexpr int kCols   = 16;
constexpr int kRows   = 8;
constexpr int kCell   = 15;
constexpr int kHeadH  = 15;   ///< the app's own, in place of the framework's 14 + 12
constexpr int kGridX  = 0;
constexpr int kGridY  = kHeadH;
constexpr int kGridW  = kCols * kCell;   // 240
constexpr int kGridH  = kRows * kCell;   // 120

/// The setup screen keeps the chrome; only the board goes fullscreen.
constexpr int kSetupTop = ui::theme::kBarH + 1;

/// The panel, at the rotation this app declares.
constexpr int kScreenW = 240;
constexpr int kScreenH = 135;

// The layout is checked at compile time. Minefield clamps an oversized board,
// so without the last assert a wider grid would compile and draw columns the
// board does not have.
static_assert(kGridX + kGridW <= kScreenW, "the board is wider than the panel");
static_assert(kGridY + kGridH <= kScreenH, "the board is taller than the panel");
static_assert(kHeadH >= 12, "the header cannot hold a line of text and a rule");
static_assert(kSetupTop + 96 < kScreenH - ui::theme::kFootH,
              "the setup blurb runs into the footer");
static_assert(kCols <= Minefield::kMaxCols && kRows <= Minefield::kMaxRows,
              "the board is bigger than Minefield will hold");

/// Degrees of turn per cell, the same on both axes. The clutch leaves no range
/// to fit a board into, so this sets only how far the wrist turns per cell.
/// Set it from the debug log's "aim" lines: what a hold swept and how fast.
constexpr float kDegPerCell = 2.5f;

// -----------------------------------------------------------------------------
//  A press moves the device
// -----------------------------------------------------------------------------
//  A thumb landing on the front face tilts the device several degrees, and
//  hysteresis is sized to reject a fraction of one. Click arrives only when the
//  finger lifts, so by then the press has moved the cursor. A press is answered
//  from where the cursor was when the finger landed: the event carries the hold
//  length, AimCursor the history.
//
//  A frozen cursor cannot be knocked, but a tap engages the clutch for as long
//  as it lasts. The lead times are AimCursor::kPressLeadMs and kReleaseLeadMs.
//  The debug log prints what a release moved.

// -----------------------------------------------------------------------------
//  The number colours are a code. A 1 has been blue and a 3 red since 1990,
//  so the colour carries the number and the board keeps them. A theme role
//  stands in where it matches.
constexpr uint16_t kNumber[9] = {
    0,                        // 0 is never drawn
    ui::rgb(0x5A, 0x9C, 0xFF),  // 1  blue
    ui::theme::kOk,             // 2  green
    ui::theme::kErr,            // 3  red
    ui::rgb(0xB0, 0x8B, 0xFF),  // 4  violet
    ui::theme::kWarn,           // 5  amber
    ui::theme::kCyan,           // 6  cyan
    ui::theme::kText,           // 7  white
    ui::theme::kDim,            // 8  grey
};

/// Opened ground, a shade off the background so a cleared region reads as one.
constexpr uint16_t kOpened = ui::rgb(0x11, 0x15, 0x1C);

// -----------------------------------------------------------------------------
struct Level {
    const char* name;
    int         mines;
    const char* blurb;
};

/// 128 cells, at the densities of the original's three settings.
constexpr Level kLevels[] = {
    {"EASY",   16, "12% - room to breathe"},
    {"MEDIUM", 20, "15% - the classic"},
    {"HARD",   27, "21% - expert density"},
};
constexpr int kLevelCount = static_cast<int>(sizeof(kLevels) / sizeof(kLevels[0]));

constexpr const char* kKeyLevel = "level";
constexpr const char* kKeyBest[kLevelCount] = {"b0", "b1", "b2"};

enum Screen : uint8_t { kSetup, kPlay };

constexpr AppInfo kInfo{
    .id       = "mine",
    .title    = "MINES",
    .subtitle = "minesweeper, aimed by wrist",
    .group    = "PLAY",
    .parent   = "games",
    .needs    = Cap::Display | Cap::Imu,
    .rotation = 1,
    // Above the sensor's 100 Hz, so no sample is skipped. The angle is the
    // integral of the rate, and a dropped sample is a turn the cursor misses.
    .tickHz   = 120,
    .drawHz   = 15,
    .accent   = ui::theme::kOk,
    .fullscreen = false,
    .what     = "Minesweeper on a generated board. Hold A and turn the wrist to aim; let go and the cursor stays.",
    .how      = "Tap A to reveal, or to chord a number whose flags add up. B flags.",
    .care     = "Flag before you reveal. A chord trusts your flags and will go off on a wrong one.",
};

}  // namespace

// -----------------------------------------------------------------------------
class MineApp : public App {
public:
    void onStart() override {
        AimCursorConfig cfg;
        cfg.cols       = kCols;
        cfg.rows       = kRows;
        cfg.degPerCell = kDegPerCell;
        _cursor.configure(cfg);

        Settings s(kInfo.id, /*readOnly*/ true);
        _level = static_cast<uint8_t>(s.getInt(kKeyLevel, 1)) % kLevelCount;
        for (int i = 0; i < kLevelCount; ++i)
            _best[i] = static_cast<uint32_t>(s.getInt(kKeyBest[i], 0));

        _screen = kSetup;
    }

    // -- input ---------------------------------------------------------------
    bool onEvent(const InputEvent& ev) override {
        if (_screen == kSetup) return setupEvent(ev);
        return playEvent(ev);
    }

    void onTick(uint32_t) override { sampleImu(); }

    void onDraw(ui::Canvas& c) override {
        if (_screen == kSetup) drawSetup(c);
        else                   drawPlay(c);
    }

    const char* hintA() const override {
        if (_screen == kSetup) return "play";
        return _field.over() ? "again" : "reveal";
    }
    const char* hintB() const override {
        if (_screen == kSetup) return "level";
        return _field.over() ? nullptr : "flag";
    }

private:
    // -- sensing -------------------------------------------------------------
    void sampleImu() {
        auto& imu = services().imu();
        if (!imu.poll()) return;

        // Axes and signs: see the header of mathx/AimCursor.h.
        _cursor.sample(imu.gyro(), imu.lastSampleUs(), services().input().down(Btn::A),
                       _screen == kPlay && !_field.over(), millis());
    }

    /// Puts the cursor on the cell a press acted on, so the display agrees.
    void settleOn(int col, int row) { _cursor.select(col, row, millis()); }

    /// Logs the figures the aiming constants are set from: what a hold swept,
    /// how fast, and how far a tap or release moved the cursor.
    void logAim(const char* what, const InputEvent& ev, int aimedCol, int aimedRow) const {
        SD_LOGD("aim", "%s %u ms  swept %.1f/%.1f deg  peak %.0f dps  left (%d,%d) aimed (%d,%d)  bias %.2f/%.2f%s",
                what, static_cast<unsigned>(ev.heldMs),
                static_cast<double>(_cursor.sweptXDeg()), static_cast<double>(_cursor.sweptYDeg()),
                static_cast<double>(_cursor.peakDps()), _cursor.col(), _cursor.row(),
                aimedCol, aimedRow, static_cast<double>(_cursor.bias().x),
                static_cast<double>(_cursor.bias().y), _cursor.biasKnown() ? "" : " (learning)");
    }

    // -- events --------------------------------------------------------------
    bool setupEvent(const InputEvent& ev) {
        if (ev.click(Btn::A)) { startBoard(); return true; }
        if (ev.click(Btn::B)) {
            _level = static_cast<uint8_t>((_level + 1) % kLevelCount);
            Settings s(kInfo.id, /*readOnly*/ false);
            s.putInt(kKeyLevel, _level);
            return true;
        }
        return false;  // Back closes the app
    }

    bool playEvent(const InputEvent& ev) {
        // Back returns to the setup screen, the only place to change the
        // level.
        if (ev.type == EvType::Back) {
            _screen = kSetup;
            apps().setChrome(true);  // setup shows the title and the battery
            return true;
        }

        // Release precedes Click, so a tap lets go here and is answered below
        // from the cell the finger landed on.
        if (ev.is(Btn::A, EvType::Release)) {
            if (!_cursor.held()) return true;
            const uint32_t now = millis();
            int col = 0, row = 0;
            _cursor.cellAt(now - AimCursor::kReleaseLeadMs, col, row);
            if (ev.heldMs >= InputService::kLongMs) logAim("hold", ev, col, row);
            _cursor.release(now, AimCursor::kReleaseLeadMs);
            return true;
        }
        if (ev.click(Btn::A)) {
            if (_field.over()) { startBoard(); return true; }
            int col = 0, row = 0;
            _cursor.cellAtPress(ev.heldMs, millis(), col, row);
            logAim("tap", ev, col, row);
            firstMoveStartsTheClock();
            _field.reveal(col, row);
            finishIfOver();
            settleOn(col, row);
            return true;
        }
        if (ev.click(Btn::B)) {
            // A flag is answered from the cell the finger landed on, as a
            // reveal is. A finished board takes none.
            if (_field.over()) return true;
            int col = 0, row = 0;
            _cursor.cellAtPress(ev.heldMs, millis(), col, row);
            logAim("flag", ev, col, row);
            _field.toggleFlag(col, row);
            settleOn(col, row);
            return true;
        }
        // A held A is the clutch. Consume its events so nothing reads a gesture.
        if (ev.longPress(Btn::A) || (ev.type == EvType::Repeat && ev.btn == Btn::A)) return true;
        return false;
    }

    // -- game ----------------------------------------------------------------
    void startBoard() {
        // A player cannot time a press to the microsecond, so micros() seeds
        // the board. The counter separates two boards started in the same
        // microsecond.
        const uint32_t seed = micros() ^ (++_boards * 2654435761u);
        _field.begin(kCols, kRows, kLevels[_level].mines, seed);
        _cursor.reset(millis());  // centred, clutch up, history forgotten
        _startMs = 0;
        _endMs   = 0;
        _screen  = kPlay;
        _flash   = nullptr;
        // The board uses every row and draws its own header. The chrome is
        // reset when the next app starts.
        apps().setChrome(false);
    }

    void firstMoveStartsTheClock() {
        // The clock starts on the first reveal, when the board is laid.
        if (_startMs == 0 && _field.state() == Minefield::State::Fresh)
            _startMs = millis();
    }

    void finishIfOver() {
        if (!_field.over() || _endMs != 0) return;
        _endMs = millis();

        if (_field.state() != Minefield::State::Won) return;
        const uint32_t secs = elapsedSec();
        if (_best[_level] != 0 && secs >= _best[_level]) return;

        // Written only on a new best, because NVS is flash.
        _best[_level] = secs;
        Settings s(kInfo.id, /*readOnly*/ false);
        s.putInt(kKeyBest[_level], static_cast<int32_t>(secs));
    }

    uint32_t elapsedSec() const {
        if (_startMs == 0) return 0;
        const uint32_t end = _endMs ? _endMs : millis();
        return (end - _startMs) / 1000u;
    }

    static void clockText(char* buf, size_t cap, uint32_t secs) {
        if (secs > 3599) secs = 3599;
        writeClock(buf, cap, secs * 1000u);
    }

    // -- drawing -------------------------------------------------------------
    // Measured against the font tables. Font2 is 8 px a digit and 10 px for an
    // M, so "MEDIUM" ends at x=68. Font0 is a flat 6, so "20 mines" runs
    // 100..148 and a right-aligned "best 12:34" starts at 166. The blurb takes
    // its own line and shows for the selected level only.
    void drawSetup(ui::Canvas& c) {
        c.textAt(120, kSetupTop + 6, "HOLD A TO AIM, TAP A TO REVEAL", ui::theme::kDim,
                 &fonts::Font0, middle_center);

        char buf[16];
        for (int i = 0; i < kLevelCount; ++i) {
            const int  y   = kSetupTop + 24 + i * 24;
            const bool sel = (i == _level);
            if (sel) {
                c.fillRect(10, y - 10, 220, 21, ui::theme::kSurface);
                c.drawRect(10, y - 10, 220, 21, ui::theme::kOk);
            }
            c.textAt(20, y, kLevels[i].name, sel ? ui::theme::kText : ui::theme::kDim,
                     &fonts::Font2, middle_left);
            c.textf(100, y, sel ? ui::theme::kDim : ui::theme::kFaint, &fonts::Font0,
                    middle_left, "%d mines", kLevels[i].mines);

            if (_best[i] != 0) {
                clockText(buf, sizeof(buf), _best[i]);
                c.textf(226, y, ui::theme::kOk, &fonts::Font0, middle_right, "best %s",
                        buf);
            }
        }

        c.textAt(120, kSetupTop + 96, kLevels[_level].blurb, ui::theme::kFaint,
                 &fonts::Font0, middle_center);
    }

    void drawPlay(ui::Canvas& c) {
        drawBoard(c);
        drawCursor(c);
        drawHeader(c);
    }

    void drawBoard(ui::Canvas& c) {
        const bool lost = _field.state() == Minefield::State::Lost;

        for (int r = 0; r < kRows; ++r) {
            for (int col = 0; col < kCols; ++col) {
                const int x = kGridX + col * kCell;
                const int y = kGridY + r * kCell;
                const Minefield::Cell cell = _field.at(col, r);

                // One pixel of ground below and right of each cell makes the
                // grid lines. That costs less than ruling two dozen lines.
                const int w = kCell - 1;

                if (!cell.revealed) {
                    c.fillRect(x, y, w, w, ui::theme::kSurface);
                    if (cell.flagged) drawFlag(c, x, y, w, lost && !cell.mine);
                    continue;
                }

                if (cell.mine) {
                    const bool blown = (col == _field.blownCol() && r == _field.blownRow());
                    c.fillRect(x, y, w, w, blown ? ui::theme::kErr : kOpened);
                    c.fillCircle(x + w / 2, y + w / 2, 4,
                                 blown ? ui::theme::kBg : ui::theme::kText);
                    continue;
                }

                c.fillRect(x, y, w, w, kOpened);
                if (cell.mines != 0)
                    c.textf(x + w / 2, y + w / 2 + 1, kNumber[cell.mines], &fonts::Font0,
                            middle_center, "%u", static_cast<unsigned>(cell.mines));
            }
        }
    }

    static void drawFlag(ui::Canvas& c, int x, int y, int w, bool wrong) {
        c.drawFastVLine(x + 5, y + 3, w - 6, ui::theme::kDim);
        c.fillTriangle(x + 5, y + 3, x + 11, y + 5, x + 5, y + 8, ui::theme::kErr);
        // After a loss, a cross marks a flag that sat on a safe cell.
        if (wrong) {
            c.drawLine(x + 1, y + 1, x + w - 2, y + w - 2, ui::theme::kErr);
            c.drawLine(x + w - 2, y + 1, x + 1, y + w - 2, ui::theme::kErr);
        }
    }

    void drawCursor(ui::Canvas& c) {
        const int x = kGridX + _cursor.col() * kCell;
        const int y = kGridY + _cursor.row() * kCell;
        const int w = kCell - 1;

        // The ring is two pixels thick and inside the cell. The board reaches
        // both panel edges, so a ring outside the top-left cell would be off
        // screen. A single line against a neighbour's fill reads as a grid
        // rule. The ring is white while the clutch is in and green when parked.
        const uint16_t col = _field.over()   ? ui::theme::kDim
                             : _cursor.held() ? ui::theme::kText
                                              : ui::theme::kOk;
        c.drawRect(x, y, w, w, col);
        c.drawRect(x + 1, y + 1, w - 2, w - 2, col);

        if (_field.over() || !_cursor.held()) return;

        // The lean dot, drawn while aiming. Inside the hysteresis band the
        // selection does not move, and without the dot that reads as dropped
        // input. The dot travels with the wrist and reaches the cell edge as
        // the cell gives. Its travel stops short of the ring, so the two never
        // merge.
        const int travel = (w - 8) / 2;
        const int dx = static_cast<int>(_cursor.leanX() * 2.0f * travel);
        const int dy = static_cast<int>(_cursor.leanY() * 2.0f * travel);
        c.fillRect(x + w / 2 + dx - 1, y + w / 2 + dy - 1, 3, 3, col);
    }

    // -----------------------------------------------------------------------
    //  The app's own header: fifteen rows for the two numbers that change
    //  during play, which leaves the board the full width. The mine count is
    //  labelled with a drawn mine, nine pixels against thirty for "MINES".
    void drawHeader(ui::Canvas& c) {
        c.fillCircle(8, 7, 4, ui::theme::kText);
        c.textf(17, 7, ui::theme::kText, &fonts::Font0, middle_left, "%d",
                _field.minesLeft());

        char buf[16];
        clockText(buf, sizeof(buf), elapsedSec());
        c.textAt(kScreenW - 4, 7, buf, ui::theme::kText, &fonts::Font0,
                 middle_right);

        // The middle slot shows the level, a flashed word or the result. The
        // framework suppresses toasts while the chrome is off.
        const char* mid   = kLevels[_level].name;
        uint16_t    tint  = ui::theme::kDim;
        if (flashing()) {
            mid  = _flash;
            tint = ui::theme::kOk;
        } else if (_field.state() == Minefield::State::Won) {
            mid  = "CLEARED";
            tint = ui::theme::kOk;
        } else if (_field.state() == Minefield::State::Lost) {
            mid  = "BOOM";
            tint = ui::theme::kErr;
        }
        c.textAt(kScreenW / 2, 7, mid, tint, &fonts::Font0, middle_center);

        c.rule(kHeadH - 1, ui::theme::kLine);
    }

    bool flashing() const {
        return _flash && static_cast<int32_t>(millis() - _flashUntilMs) < 0;
    }
    void flash(const char* msg) {
        _flash        = msg;
        _flashUntilMs = millis() + kFlashMs;
    }

    // -- state ---------------------------------------------------------------
    Minefield _field;
    AimCursor _cursor;

    /// How long a word sits in the middle of the header.
    static constexpr uint32_t kFlashMs = 800;

    const char* _flash        = nullptr;
    uint32_t    _flashUntilMs = 0;

    uint32_t _startMs = 0;
    uint32_t _endMs   = 0;
    uint32_t _boards  = 0;
    uint32_t _best[kLevelCount]{};

    uint8_t  _level  = 1;
    Screen   _screen = kSetup;
};

SD_REGISTER_APP(MineApp, kInfo)

}  // namespace sd
