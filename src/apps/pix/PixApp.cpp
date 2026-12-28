// -----------------------------------------------------------------------------
//  PIX: Fill-a-Pix, the inference of Minesweeper without its luck.
//
//  The numbers count a neighbourhood as in Minesweeper. The 3x3 includes the
//  cell itself, so a clue reads 0 to 9, and the player shades the cells it
//  counts.
//
//  There is no lose state. Every shipped puzzle was accepted only when a solver
//  that never guesses finished it, so every position has a next move that
//  follows. A wrong cell is a broken clue in red, and one press undoes it.
//
//  The puzzles are baked. Making one costs a solver run per clue removed, which
//  would stall an S3 to produce the same bytes every time.
//  tools/make_fillapix.py writes the table to PixPuzzles.h and the device reads
//  it out of flash. Forty boards are 6.5 KB, and the app copies none of it.
//
//  A board can span several sittings. The marks are packed two bits to a cell
//  (41 bytes) and written on the way out. The clock is written with them, so a
//  resumed puzzle keeps its time.
// -----------------------------------------------------------------------------
#include "apps/pix/PixPuzzles.h"
#include "core/App.h"
#include "core/AppManager.h"
#include "core/Log.h"
#include "mathx/AimCursor.h"
#include "mathx/Fillapix.h"
#include "mathx/Stopwatch.h"
#include "services/ServiceHub.h"
#include "services/Settings.h"
#include "ui/Canvas.h"
#include "ui/Widgets.h"

#include <cstdio>

namespace sd {
namespace {

// -----------------------------------------------------------------------------
//  Geometry
// -----------------------------------------------------------------------------
//  Thirteen-pixel cells on an 18x9 board: 162 cells. A picture needs many
//  cells and a thumb needs large ones, and this size trades between the two.
//  Twelve pixels of interior leave the cursor ring a place outside the fill, so
//  the ring does not hide whether the cell is shaded.
//
//  234 x 117 leaves three pixels either side and one above. The ring is drawn
//  in that margin.
// -----------------------------------------------------------------------------
constexpr int kScreenW = 240;
constexpr int kScreenH = 135;

constexpr int kCell   = 13;
constexpr int kHeadH  = 15;
constexpr int kGridW  = kPixCols * kCell;   // 234
constexpr int kGridH  = kPixRows * kCell;   // 117
constexpr int kGridX  = (kScreenW - kGridW) / 2;
constexpr int kGridY  = kHeadH + 1;

constexpr int kSetupTop = ui::theme::kBarH + 1;

/// Two bits a cell, rounded up. Shared so buffer and board agree on the size.
constexpr size_t kPackedBytes = (static_cast<size_t>(kPixCells) + 3) / 4;

static_assert(kGridX + kGridW < kScreenW, "the board is wider than the panel");
static_assert(kGridY + kGridH <= kScreenH, "the board is taller than the panel");
static_assert(kGridX >= 1, "no gutter at the sides for the cursor ring");
static_assert(kGridY - 1 >= kHeadH, "the cursor ring overruns the header");
static_assert(kPixCols <= Fillapix::kMaxCols && kPixRows <= Fillapix::kMaxRows,
              "the baked puzzles are bigger than Fillapix will hold");
static_assert(kPixNoClue == Fillapix::kNoClue,
              "the table and the board disagree about what 'no clue' means");

/// Degrees of turn per cell, both axes. Finer than MINES because the cells are
/// smaller. The clutch leaves no range to fit a board into, so this sets only
/// how far the wrist turns per cell. Set it from the debug build's "aim" log
/// lines.
constexpr float kDegPerCell = 2.2f;

// -----------------------------------------------------------------------------
//  Colours
// -----------------------------------------------------------------------------
//  The shading is the picture, so it is brighter than the clue numbers.
constexpr uint16_t kUnknown = ui::theme::kSurface;
constexpr uint16_t kEmpty   = ui::rgb(0x08, 0x0A, 0x0E);  ///< ruled out, darker than the ground
constexpr uint16_t kShaded  = ui::rgb(0x4E, 0x93, 0xD6);

constexpr const char* kKeyPuzzle = "puz";
constexpr const char* kKeyDone   = "done";
constexpr const char* kKeyMarks  = "marks";
constexpr const char* kKeyMarkOf = "markof";
constexpr const char* kKeySecs   = "secs";
constexpr const char* kKeySet    = "set";

/// FNV-1a over every clue. Progress saved against a different puzzle set is
/// dropped. A regenerated set keeps the blobs' sizes, so getBlob cannot tell
/// the sets apart.
constexpr uint32_t puzzleSetId() {
    uint32_t h = 2166136261u;
    for (const auto& puzzle : kPixClues)
        for (uint8_t clue : puzzle) h = (h ^ clue) * 16777619u;
    return h;
}
constexpr uint32_t kPixSetId = puzzleSetId();

enum Screen : uint8_t { kSetup, kPlay };

constexpr AppInfo kInfo{
    .id       = "pix",
    .title    = "PIX",
    .subtitle = "fill-a-pix, no guessing",
    .group    = "PLAY",
    .parent   = "games",
    .needs    = Cap::Display | Cap::Imu,
    .rotation = 1,
    .tickHz   = 120,
    .drawHz   = 15,
    .accent   = ui::theme::kCyan,
    .fullscreen = false,
    .what     = "Fill-a-Pix. A clue counts the shaded cells in its 3x3, itself included, and a picture comes out.",
    .how      = "Hold A and turn to aim. Tap A to shade, B to rule out; both are toggles.",
    .care     = "No luck in it anywhere: every board is deducible. A red clue is a mistake you can take back.",
};

}  // namespace

// -----------------------------------------------------------------------------
class PixApp : public App {
public:
    void onStart() override {
        AimCursorConfig cfg;
        cfg.cols       = kPixCols;
        cfg.rows       = kPixRows;
        cfg.degPerCell = kDegPerCell;
        _cursor.configure(cfg);

        load();
        _screen = kSetup;
    }

    void onStop() override { save(); }

    bool onEvent(const InputEvent& ev) override {
        return (_screen == kSetup) ? setupEvent(ev) : playEvent(ev);
    }

    void onTick(uint32_t) override { sampleImu(); }

    void onDraw(ui::Canvas& c) override {
        if (_screen == kSetup) drawSetup(c);
        else                   drawPlay(c);
    }

    const char* hintA() const override {
        if (_screen == kSetup) return solvedHere() ? "again" : "play";
        return "shade";
    }
    const char* hintB() const override {
        return (_screen == kSetup) ? "next" : "rule out";
    }

private:
    // -- sensing -------------------------------------------------------------
    void sampleImu() {
        auto& imu = services().imu();
        if (!imu.poll()) return;

        // Axes and signs: see the header of mathx/AimCursor.h.
        _cursor.sample(imu.gyro(), imu.lastSampleUs(), services().input().down(Btn::A),
                       _screen == kPlay && !_board.solved(), millis());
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
        if (ev.click(Btn::A)) { startPuzzle(_puzzle, /*fresh*/ solvedHere()); return true; }
        if (ev.click(Btn::B)) {
            _puzzle = static_cast<uint8_t>((_puzzle + 1) % kPixCount);
            _dirty  = true;
            return true;
        }
        if (ev.longPress(Btn::A)) { jumpToUnsolved(); return true; }
        return false;
    }

    bool playEvent(const InputEvent& ev) {
        if (ev.type == EvType::Back) {
            save();
            _screen = kSetup;
            apps().setChrome(true);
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
        if (ev.click(Btn::A) || ev.click(Btn::B)) {
            if (_board.solved()) return true;   // a solved board takes no marks
            int col = 0, row = 0;
            _cursor.cellAtPress(ev.heldMs, millis(), col, row);
            logAim(ev.btn == Btn::A ? "shade" : "rule", ev, col, row);
            if (_startMs == 0) _startMs = millis();
            if (ev.click(Btn::A)) _board.toggleShade(col, row);
            else                  _board.toggleEmpty(col, row);
            _dirty = true;
            settleOn(col, row);
            noteIfSolved();
            return true;
        }
        // A held A is the clutch. Consume its events so nothing reads a gesture.
        if (ev.longPress(Btn::A) || (ev.type == EvType::Repeat && ev.btn == Btn::A)) return true;
        return false;
    }

    // -- puzzle --------------------------------------------------------------
    bool solvedFlag(int i) const {
        return (_done[i / 8] >> (i % 8)) & 1;
    }
    void setSolvedFlag(int i) {
        _done[i / 8] = static_cast<uint8_t>(_done[i / 8] | (1u << (i % 8)));
    }
    bool solvedHere() const { return solvedFlag(_puzzle); }

    int solvedTotal() const {
        int n = 0;
        for (int i = 0; i < kPixCount; ++i)
            if (solvedFlag(i)) ++n;
        return n;
    }

    void jumpToUnsolved() {
        for (int step = 1; step <= kPixCount; ++step) {
            const int i = (_puzzle + step) % kPixCount;
            if (!solvedFlag(i)) { _puzzle = static_cast<uint8_t>(i); return; }
        }
        flash("ALL DONE");
    }

    void startPuzzle(int which, bool fresh) {
        _puzzle = static_cast<uint8_t>(which % kPixCount);
        _board.begin(kPixCols, kPixRows, kPixClues[_puzzle]);

        // Marks restore only onto their own board. A solved one starts over.
        if (!fresh && _markOf == _puzzle && _markLen == _board.packedBytes())
            _board.unpack(_marks, _markLen);
        else
            _elapsed = 0;

        _startMs = 0;
        _flash   = nullptr;
        _screen  = kPlay;
        _dirty   = true;

        _cursor.reset(millis());  // centred, clutch up, history forgotten
        apps().setChrome(false);
    }

    void noteIfSolved() {
        if (!_board.solved() || solvedHere()) return;
        setSolvedFlag(_puzzle);
        _dirty = true;
        flash("SOLVED");
        save();
    }

    uint32_t elapsedSec() const {
        uint32_t secs = _elapsed;
        if (_startMs != 0 && !_board.solved()) secs += (millis() - _startMs) / 1000u;
        return secs;
    }

    // -- storage -------------------------------------------------------------
    void load() {
        Settings s(kInfo.id, /*readOnly*/ true);
        _puzzle  = static_cast<uint8_t>(s.getInt(kKeyPuzzle, 0)) % kPixCount;
        // A save with no set id predates the check, and its set is this one.
        if (s.has(kKeySet) &&
            static_cast<uint32_t>(s.getInt(kKeySet, 0)) != kPixSetId) return;
        _markOf  = static_cast<int16_t>(s.getInt(kKeyMarkOf, -1));
        _elapsed = static_cast<uint32_t>(s.getInt(kKeySecs, 0));
        if (!s.getBlob(kKeyDone, _done, sizeof(_done)))
            for (auto& b : _done) b = 0;
        _markLen = s.getBlob(kKeyMarks, _marks, sizeof(_marks)) ? sizeof(_marks) : 0;
    }

    void save() {
        if (!_dirty) return;
        Settings s(kInfo.id, /*readOnly*/ false);
        if (!s.ok()) return;
        _dirty = false;

        s.putInt(kKeyPuzzle, _puzzle);
        s.putInt(kKeySet, static_cast<int32_t>(kPixSetId));
        s.putBlob(kKeyDone, _done, sizeof(_done));

        if (!_board.ready()) return;
        // The clock is stored beside the marks, so a resumed puzzle keeps its
        // time.
        _elapsed = elapsedSec();
        _startMs = millis();
        _board.pack(_marks, sizeof(_marks));
        _markLen = sizeof(_marks);
        _markOf  = static_cast<int16_t>(_puzzle);
        s.putBlob(kKeyMarks, _marks, sizeof(_marks));
        s.putInt(kKeyMarkOf, _markOf);
        s.putInt(kKeySecs, static_cast<int32_t>(_elapsed));
    }

    // -- drawing -------------------------------------------------------------
    void drawSetup(ui::Canvas& c) {
        c.textf(120, kSetupTop + 8, ui::theme::kDim, &fonts::Font0, middle_center,
                "%d OF %d SOLVED", solvedTotal(), kPixCount);

        c.textf(120, kSetupTop + 36, ui::theme::kText, &fonts::Font2, middle_center,
                "PUZZLE %d", _puzzle + 1);

        const bool done = solvedHere();
        const bool part = (!done && _markOf == _puzzle && _markLen != 0);
        c.textAt(120, kSetupTop + 58,
                 done ? "solved - A plays it again"
                      : part ? "in progress - A picks it up"
                             : "not started",
                 done ? ui::theme::kOk : ui::theme::kDim,
                 &fonts::Font0, middle_center);

        c.textAt(120, kSetupTop + 80, "a clue counts the shaded in its 3x3,",
                 ui::theme::kFaint, &fonts::Font0, middle_center);
        c.textAt(120, kSetupTop + 92, "itself included. no guessing, ever",
                 ui::theme::kFaint, &fonts::Font0, middle_center);

        if (flashing())
            c.textAt(120, kSetupTop + 20, _flash, ui::theme::kOk, &fonts::Font0,
                     middle_center);
    }

    void drawPlay(ui::Canvas& c) {
        drawBoard(c);
        drawCursor(c);
        drawHeader(c);
    }

    void drawBoard(ui::Canvas& c) {
        const bool done = _board.solved();
        const int  w    = kCell - 1;

        for (int r = 0; r < kPixRows; ++r) {
            for (int col = 0; col < kPixCols; ++col) {
                const int x = kGridX + col * kCell;
                const int y = kGridY + r * kCell;
                const Fillapix::Mark m = _board.mark(col, r);

                const uint16_t fill = (m == Fillapix::Mark::Shaded)  ? kShaded
                                      : (m == Fillapix::Mark::Empty) ? kEmpty
                                                                     : kUnknown;
                c.fillRect(x, y, w, w, fill);

                // A solved board drops the numbers and shows the picture alone.
                if (done || !_board.hasClue(col, r)) continue;

                c.textf(x + w / 2, y + w / 2, clueColour(col, r, m), &fonts::Font0,
                        middle_center, "%u",
                        static_cast<unsigned>(_board.clue(col, r)));
            }
        }
    }

    /// Dims a met clue and draws a broken one in red.
    uint16_t clueColour(int col, int row, Fillapix::Mark m) const {
        if (_board.clueBroken(col, row)) return ui::theme::kErr;
        const bool shaded = (m == Fillapix::Mark::Shaded);
        if (_board.clueMet(col, row))
            return shaded ? ui::rgb(0x2E, 0x5A, 0x86) : ui::theme::kFaint;
        return shaded ? ui::theme::kBg : ui::theme::kText;
    }

    void drawCursor(ui::Canvas& c) {
        const int x = kGridX + _cursor.col() * kCell;
        const int y = kGridY + _cursor.row() * kCell;
        const int w = kCell - 1;

        // The ring goes around the cell. A fill over it would hide whether the
        // cell is shaded. Amber shows against all three fills, and the ring is
        // white while the clutch is in.
        const uint16_t ring = _cursor.held() ? ui::theme::kText : ui::theme::kAccent;
        c.drawRect(x - 1, y - 1, w + 2, w + 2, ring);

        if (_board.solved() || !_cursor.held()) return;
        drawLean(c, x, y, w, ring);
    }

    /// Thickens the ring's edge on the side the wrist pushes toward. Inside the
    /// hysteresis band the selection does not move, and without this that reads
    /// as a dropped press. The mark reaches the full edge as the cell gives.
    void drawLean(ui::Canvas& c, int x, int y, int w, uint16_t ring) const {
        const float lx = _cursor.leanX(), ly = _cursor.leanY();
        const int   nx = static_cast<int>((lx < 0 ? -lx : lx) * 2.0f * w);
        const int   ny = static_cast<int>((ly < 0 ? -ly : ly) * 2.0f * w);

        if (nx > 1)
            c.drawFastVLine((lx > 0) ? x + w - 1 : x, y + (w - nx) / 2, nx, ring);
        if (ny > 1)
            c.drawFastHLine(x + (w - ny) / 2, (ly > 0) ? y + w - 1 : y, ny, ring);
    }

    void drawHeader(ui::Canvas& c) {
        c.textf(4, 7, ui::theme::kText, &fonts::Font0, middle_left, "%d/%d",
                _board.metCount(), _board.clueCount());

        char buf[16];
        const uint32_t secs = elapsedSec() > 3599 ? 3599 : elapsedSec();
        writeClock(buf, sizeof(buf), secs * 1000u);
        c.textAt(kScreenW - 4, 7, buf, ui::theme::kText, &fonts::Font0, middle_right);

        const char* mid  = nullptr;
        uint16_t    tint = ui::theme::kDim;
        if (flashing())            { mid = _flash;  tint = ui::theme::kOk; }
        else if (_board.solved())  { mid = "SOLVED"; tint = ui::theme::kOk; }
        if (mid) c.textAt(kScreenW / 2, 7, mid, tint, &fonts::Font0, middle_center);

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
    static constexpr uint32_t kFlashMs = 1200;

    Fillapix  _board;
    AimCursor _cursor;

    const char* _flash        = nullptr;
    uint32_t    _flashUntilMs = 0;

    uint32_t _startMs = 0;   ///< when this sitting began, 0 until the first mark
    uint32_t _elapsed = 0;   ///< seconds carried over from earlier sittings

    uint8_t  _marks[kPackedBytes]{};
    size_t   _markLen = 0;
    int16_t  _markOf  = -1;  ///< which puzzle _marks belongs to
    uint8_t  _done[(kPixCount + 7) / 8]{};

    uint8_t  _puzzle = 0;
    bool     _dirty  = false;  ///< nothing to write if nothing happened
    Screen   _screen = kSetup;
};

SD_REGISTER_APP(PixApp, kInfo)

}  // namespace sd
