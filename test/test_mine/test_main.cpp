// -----------------------------------------------------------------------------
//  Host tests for Minefield and AimCursor.  pio test -e native
//
//  The board tests run across a sweep of seeds, because the properties belong
//  to the generator. "The opening move is always safe" is a claim about all
//  boards, and one seed cannot tell a rule that holds from one that happened
//  to hold.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cmath>

#include "mathx/Minefield.h"
#include "mathx/AimCursor.h"

using namespace sd;

namespace {

// The board the app plays on, so the tests exercise its shape.
constexpr int kCols  = 16;
constexpr int kRows  = 8;
constexpr int kMines = 20;

int countMines(const Minefield& f) {
    int n = 0;
    for (int r = 0; r < f.rows(); ++r)
        for (int c = 0; c < f.cols(); ++c)
            if (f.at(c, r).mine) ++n;
    return n;
}

int countRevealed(const Minefield& f) {
    int n = 0;
    for (int r = 0; r < f.rows(); ++r)
        for (int c = 0; c < f.cols(); ++c)
            if (f.at(c, r).revealed) ++n;
    return n;
}

/// Recomputes every neighbour count from the mines alone, so the board's own
/// arithmetic is checked against an independent pass.
bool neighbourCountsAgree(const Minefield& f) {
    for (int r = 0; r < f.rows(); ++r) {
        for (int c = 0; c < f.cols(); ++c) {
            if (f.at(c, r).mine) continue;
            int n = 0;
            for (int dr = -1; dr <= 1; ++dr)
                for (int dc = -1; dc <= 1; ++dc)
                    if ((dc || dr) && f.at(c + dc, r + dr).mine) ++n;
            if (f.at(c, r).mines != n) return false;
        }
    }
    return true;
}

/// Turns over every cell that is not a mine, to show that the win fires
/// exactly on the last one.
bool playOutSafely(Minefield& f) {
    for (int r = 0; r < f.rows(); ++r)
        for (int c = 0; c < f.cols(); ++c)
            if (!f.at(c, r).mine && !f.at(c, r).revealed)
                if (!f.reveal(c, r)) return false;
    return true;
}

}  // namespace

// -----------------------------------------------------------------------------
//  Generation
// -----------------------------------------------------------------------------
void test_opening_move_is_always_safe(void) {
    // Every cell on the board, as the opening move, on a different seed each
    // time. If any placement can put a mine under the first press this finds it.
    for (int r = 0; r < kRows; ++r) {
        for (int c = 0; c < kCols; ++c) {
            Minefield f;
            f.begin(kCols, kRows, kMines, static_cast<uint32_t>(r * kCols + c + 1));
            TEST_ASSERT_TRUE(f.reveal(c, r));
            TEST_ASSERT_FALSE(f.at(c, r).mine);
            TEST_ASSERT_NOT_EQUAL(Minefield::State::Lost, f.state());
        }
    }
}

void test_opening_move_clears_its_whole_neighbourhood(void) {
    // The stronger promise: the first move opens a region, not a lone number.
    for (uint32_t seed = 1; seed <= 200; ++seed) {
        Minefield f;
        f.begin(kCols, kRows, kMines, seed);
        f.reveal(8, 4);
        // A clear 3x3 means the centre has no neighbouring mines, so the press
        // floods and the whole ring opens with it. Nine is the floor: it is
        // the count when every cell of the ring is itself a number.
        for (int dr = -1; dr <= 1; ++dr)
            for (int dc = -1; dc <= 1; ++dc) {
                TEST_ASSERT_FALSE(f.at(8 + dc, 4 + dr).mine);
                TEST_ASSERT_TRUE(f.at(8 + dc, 4 + dr).revealed);
            }
        TEST_ASSERT_EQUAL(0, f.at(8, 4).mines);
        TEST_ASSERT_GREATER_OR_EQUAL(9, countRevealed(f));
    }
}

void test_mine_count_is_exact_and_counts_agree(void) {
    for (uint32_t seed = 1; seed <= 200; ++seed) {
        Minefield f;
        f.begin(kCols, kRows, kMines, seed);
        f.reveal(0, 0);
        TEST_ASSERT_EQUAL(kMines, countMines(f));
        TEST_ASSERT_EQUAL(kMines, f.mines());
        TEST_ASSERT_TRUE(neighbourCountsAgree(f));
    }
}

void test_more_mines_than_fit_is_clamped_not_hung(void) {
    Minefield f;
    f.begin(5, 5, 900, 7);       // 25 cells, 9 of them spoken for
    f.reveal(2, 2);
    TEST_ASSERT_EQUAL(16, f.mines());
    TEST_ASSERT_EQUAL(16, countMines(f));
    TEST_ASSERT_TRUE(neighbourCountsAgree(f));
}

void test_a_seed_is_the_board(void) {
    Minefield a, b, c;
    a.begin(kCols, kRows, kMines, 4242);
    b.begin(kCols, kRows, kMines, 4242);
    c.begin(kCols, kRows, kMines, 4243);
    a.reveal(3, 3);
    b.reveal(3, 3);
    c.reveal(3, 3);

    int sameAsB = 0, sameAsC = 0;
    for (int r = 0; r < kRows; ++r)
        for (int cc = 0; cc < kCols; ++cc) {
            if (a.at(cc, r).mine == b.at(cc, r).mine) ++sameAsB;
            if (a.at(cc, r).mine == c.at(cc, r).mine) ++sameAsC;
        }
    TEST_ASSERT_EQUAL(kCols * kRows, sameAsB);   // reproducible
    TEST_ASSERT_LESS_THAN(kCols * kRows, sameAsC);  // and not a constant
}

// -----------------------------------------------------------------------------
//  Revealing
// -----------------------------------------------------------------------------
void test_flood_stops_at_the_numbers(void) {
    for (uint32_t seed = 1; seed <= 100; ++seed) {
        Minefield f;
        f.begin(kCols, kRows, kMines, seed);
        f.reveal(8, 4);
        // Nothing revealed may be a mine, and every revealed blank must have
        // revealed all eight neighbours: "the flood ran to completion and
        // stopped only at numbers", stated locally.
        for (int r = 0; r < kRows; ++r)
            for (int c = 0; c < kCols; ++c) {
                if (!f.at(c, r).revealed) continue;
                TEST_ASSERT_FALSE(f.at(c, r).mine);
                if (f.at(c, r).mines != 0) continue;
                for (int dr = -1; dr <= 1; ++dr)
                    for (int dc = -1; dc <= 1; ++dc)
                        if (f.inBounds(c + dc, r + dr))
                            TEST_ASSERT_TRUE(f.at(c + dc, r + dr).revealed);
            }
    }
}

void test_a_flag_stops_a_reveal_and_a_flood(void) {
    Minefield f;
    f.begin(kCols, kRows, kMines, 99);
    f.reveal(8, 4);                       // lay the board and open a region

    // Find a still-covered safe cell, flag it, and check that a direct press
    // does not turn it over.
    for (int r = 0; r < kRows; ++r)
        for (int c = 0; c < kCols; ++c) {
            if (f.at(c, r).revealed || f.at(c, r).mine) continue;
            f.toggleFlag(c, r);
            TEST_ASSERT_TRUE(f.at(c, r).flagged);
            f.reveal(c, r);
            TEST_ASSERT_FALSE(f.at(c, r).revealed);
            f.toggleFlag(c, r);
            TEST_ASSERT_FALSE(f.at(c, r).flagged);
            return;
        }
    TEST_FAIL_MESSAGE("no covered safe cell to flag");
}

void test_flag_count_tracks_both_ways(void) {
    Minefield f;
    f.begin(kCols, kRows, kMines, 5);
    TEST_ASSERT_EQUAL(kMines, f.minesLeft());
    f.toggleFlag(0, 0);
    f.toggleFlag(1, 0);
    TEST_ASSERT_EQUAL(kMines - 2, f.minesLeft());
    f.toggleFlag(0, 0);
    TEST_ASSERT_EQUAL(kMines - 1, f.minesLeft());
}

void test_hitting_a_mine_ends_it_and_shows_the_board(void) {
    Minefield f;
    f.begin(kCols, kRows, kMines, 31);
    f.reveal(0, 0);

    for (int r = 0; r < kRows; ++r)
        for (int c = 0; c < kCols; ++c)
            if (f.at(c, r).mine) {
                TEST_ASSERT_FALSE(f.reveal(c, r));
                TEST_ASSERT_EQUAL(Minefield::State::Lost, f.state());
                TEST_ASSERT_EQUAL(c, f.blownCol());
                TEST_ASSERT_EQUAL(r, f.blownRow());
                TEST_ASSERT_EQUAL(kMines, countMines(f));
                for (int rr = 0; rr < kRows; ++rr)
                    for (int cc = 0; cc < kCols; ++cc)
                        if (f.at(cc, rr).mine)
                            TEST_ASSERT_TRUE(f.at(cc, rr).revealed);
                return;
            }
    TEST_FAIL_MESSAGE("a board of mines had none");
}

void test_a_finished_board_takes_no_more_moves(void) {
    Minefield f;
    f.begin(kCols, kRows, kMines, 77);
    f.reveal(0, 0);
    for (int r = 0; r < kRows; ++r)
        for (int c = 0; c < kCols; ++c)
            if (f.at(c, r).mine) { f.reveal(c, r); r = kRows; break; }

    const int was = countRevealed(f);
    f.reveal(0, 0);
    f.toggleFlag(0, 0);
    f.chord(0, 0);
    TEST_ASSERT_EQUAL(was, countRevealed(f));
    TEST_ASSERT_EQUAL(Minefield::State::Lost, f.state());
}

// -----------------------------------------------------------------------------
//  Winning
// -----------------------------------------------------------------------------
void test_the_win_is_exactly_the_last_safe_cell(void) {
    for (uint32_t seed = 1; seed <= 100; ++seed) {
        Minefield f;
        f.begin(kCols, kRows, kMines, seed);
        f.reveal(8, 4);
        TEST_ASSERT_EQUAL(Minefield::State::Playing, f.state());
        TEST_ASSERT_TRUE(playOutSafely(f));
        TEST_ASSERT_EQUAL(Minefield::State::Won, f.state());
        TEST_ASSERT_EQUAL(0, f.remaining());
        // A win also flags every mine left bare.
        TEST_ASSERT_EQUAL(0, f.minesLeft());
        for (int r = 0; r < kRows; ++r)
            for (int c = 0; c < kCols; ++c)
                TEST_ASSERT_TRUE(f.at(c, r).mine == f.at(c, r).flagged);
    }
}

// -----------------------------------------------------------------------------
//  Chording
// -----------------------------------------------------------------------------
void test_chord_waits_until_the_flags_account_for_the_number(void) {
    Minefield f;
    f.begin(kCols, kRows, kMines, 12);
    f.reveal(8, 4);

    for (int r = 0; r < kRows; ++r)
        for (int c = 0; c < kCols; ++c) {
            if (!f.at(c, r).revealed || f.at(c, r).mines == 0) continue;

            const int before = countRevealed(f);
            f.chord(c, r);  // no flags yet
            TEST_ASSERT_EQUAL(before, countRevealed(f));

            // Flag its mines properly, then chord again: now it must open.
            int flagged = 0;
            for (int dr = -1; dr <= 1; ++dr)
                for (int dc = -1; dc <= 1; ++dc)
                    if ((dc || dr) && f.at(c + dc, r + dr).mine) {
                        f.toggleFlag(c + dc, r + dr);
                        ++flagged;
                    }
            TEST_ASSERT_EQUAL(f.at(c, r).mines, flagged);
            TEST_ASSERT_TRUE(f.chord(c, r));
            TEST_ASSERT_GREATER_THAN(before, countRevealed(f));
            TEST_ASSERT_NOT_EQUAL(Minefield::State::Lost, f.state());
            return;
        }
    TEST_FAIL_MESSAGE("no revealed number to chord on");
}

void test_chord_on_a_wrong_flag_detonates(void) {
    // A chord trusts the player's flags, so a misplaced one is fatal. It does
    // not check the board first.
    Minefield f;
    f.begin(kCols, kRows, kMines, 8);
    f.reveal(8, 4);

    for (int r = 0; r < kRows; ++r)
        for (int c = 0; c < kCols; ++c) {
            if (!f.at(c, r).revealed || f.at(c, r).mines != 1) continue;
            // Flag a safe neighbour and leave the real mine bare.
            int fc = -1, fr = -1;
            for (int dr = -1; dr <= 1 && fc < 0; ++dr)
                for (int dc = -1; dc <= 1; ++dc) {
                    const int nc = c + dc, nr = r + dr;
                    if ((!dc && !dr) || !f.inBounds(nc, nr)) continue;
                    if (!f.at(nc, nr).mine && !f.at(nc, nr).revealed) {
                        fc = nc; fr = nr; break;
                    }
                }
            if (fc < 0) continue;
            f.toggleFlag(fc, fr);
            TEST_ASSERT_FALSE(f.chord(c, r));
            TEST_ASSERT_EQUAL(Minefield::State::Lost, f.state());
            return;
        }
    TEST_FAIL_MESSAGE("no 1 with a safe covered neighbour");
}

void test_a_press_on_a_number_is_a_chord(void) {
    // The two-button mapping depends on this: one press, and the cell decides
    // the act.
    Minefield f;
    f.begin(kCols, kRows, kMines, 21);
    f.reveal(8, 4);

    for (int r = 0; r < kRows; ++r)
        for (int c = 0; c < kCols; ++c) {
            if (!f.at(c, r).revealed || f.at(c, r).mines == 0) continue;
            for (int dr = -1; dr <= 1; ++dr)
                for (int dc = -1; dc <= 1; ++dc)
                    if ((dc || dr) && f.at(c + dc, r + dr).mine)
                        f.toggleFlag(c + dc, r + dr);
            const int before = countRevealed(f);
            f.reveal(c, r);             // already revealed -> chords
            TEST_ASSERT_GREATER_THAN(before, countRevealed(f));
            return;
        }
    TEST_FAIL_MESSAGE("no revealed number found");
}

// -----------------------------------------------------------------------------
//  The cursor
// -----------------------------------------------------------------------------
namespace {

/// The cursor keeps a history, so every update needs a time. Ten milliseconds a
/// call is the sensor's rate, and the same figure goes in as dt.
uint32_t gNow = 10000;
uint32_t tick() { gNow += 10; return gNow; }
constexpr float kDt = 0.01f;

/// Configured like the app, reset, and with the clutch already in: the state
/// most of these tests are about.
AimCursor makeCursor(float hyst = 0.15f) {
    AimCursorConfig cfg;
    cfg.cols       = kCols;
    cfg.rows       = kRows;
    cfg.degPerCell = 2.5f;
    cfg.hysteresis = hyst;
    AimCursor cur;
    cur.configure(cfg);
    cur.reset(tick());
    cur.grab(tick());
    return cur;
}

/// Turns the device by `deg` about body axis `axis`, right-hand rule, over
/// `steps` samples, fed the way the app feeds it: a rate and the interval.
/// Returns true if the cell changed at any point.
bool turnAbout(AimCursor& cur, const Vec3& axis, float deg, int steps = 10) {
    const float rate  = deg / (static_cast<float>(steps) * kDt);
    bool        moved = false;
    for (int i = 0; i < steps; ++i)
        if (cur.turn(axis * rate, kDt, tick())) moved = true;
    return moved;
}

const Vec3 kAxisX{1.0f, 0.0f, 0.0f};
const Vec3 kAxisY{0.0f, 1.0f, 0.0f};
const Vec3 kAxisZ{0.0f, 0.0f, 1.0f};
const Vec3 kStill{};

/// The body axis a turn about moves the cursor across the board, and the one
/// that moves it down. They are named here so the axis convention is one edit.
/// Every test except test_the_cursor_goes_to_the_low_side is about hysteresis,
/// clamping, the trail or the bias. Those need only a turn that moves the
/// cursor, whichever wrist motion it is.
const Vec3 kTurnAcross = kAxisX;
const Vec3 kTurnDown   = -kAxisY;

}  // namespace

void test_the_cursor_goes_to_the_low_side(void) {
    // The one sign convention in the feature. Measured on the panel at the
    // rotation the games draw (landscape), with +Z out of the screen toward the
    // viewer:
    //
    //     screen-right = -Y        screen-up = +X
    //
    // The cursor takes the low side, as anything loose on a tray would. The
    // test turns gravity through the same rotation and asserts which edge came
    // out low, so the arithmetic is held to a physical claim. A wrong sign
    // mirrors the game.
    {
        const Vec3 up = rotateAround(Vec3{0.0f, 0.0f, 1.0f}, kAxisX, toRad(-10.0f));
        TEST_ASSERT_TRUE(up.y > 0.0f);

        AimCursor cur = makeCursor();
        turnAbout(cur, kTurnAcross, 10.0f);
        TEST_ASSERT_EQUAL(kCols / 2 + 4, cur.col());   // ten degrees is four cells, right
        TEST_ASSERT_EQUAL(kRows / 2, cur.row());       // and nothing leaks into the other axis
    }
    {
        // A negative turn about Y lifts +X, so -X, the screen's bottom, is
        // low. Three cells, not four, because the board has eight rows.
        const Vec3 up = rotateAround(Vec3{0.0f, 0.0f, 1.0f}, kAxisY, toRad(7.5f));
        TEST_ASSERT_TRUE(up.x > 0.0f);

        AimCursor cur = makeCursor();
        turnAbout(cur, kTurnDown, 7.5f);
        TEST_ASSERT_EQUAL(kRows / 2 + 3, cur.row());   // down the screen
        TEST_ASSERT_EQUAL(kCols / 2, cur.col());
    }
}

void test_nothing_moves_while_the_clutch_is_up(void) {
    // Turning the device back to a comfortable angle is also a turn. With the
    // clutch up it does not count.
    AimCursor cur = makeCursor();
    cur.release(tick(), 0);
    TEST_ASSERT_FALSE(cur.held());
    TEST_ASSERT_FALSE(turnAbout(cur, kTurnAcross, 40.0f));
    TEST_ASSERT_EQUAL(kCols / 2, cur.col());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, cur.leanX());

    // Grabbing again starts from where it was left, not from where the wrist is.
    cur.grab(tick());
    turnAbout(cur, kTurnAcross, 2.5f);
    TEST_ASSERT_EQUAL(kCols / 2 + 1, cur.col());
}

void test_a_release_freezes_on_the_cell_before_the_finger_came_off(void) {
    // Letting go moves the device as pressing does. The cell the cursor is
    // knocked onto in the last tens of milliseconds is not the one the player
    // was looking at, so a release looks back.
    AimCursor cur = makeCursor();
    turnAbout(cur, kTurnAcross, 7.5f);                                // three cells, deliberately
    const int aimed = cur.col();
    for (int i = 0; i < 4; ++i) cur.turn(kStill, kDt, tick());  // 40 ms of holding it there

    // The release jolt: a sharp three degrees in the 40 ms before the switch opens.
    turnAbout(cur, kTurnAcross, 3.0f, 4);
    TEST_ASSERT_NOT_EQUAL(aimed, cur.col());

    cur.release(tick(), 60);
    TEST_ASSERT_EQUAL(aimed, cur.col());
    TEST_ASSERT_FALSE(cur.held());
}

void test_a_release_keeps_a_move_that_was_finished(void) {
    // The other half: a player who moves, sees the cursor arrive and lets go
    // gets the cell they moved to. Reaction time is hundreds of milliseconds
    // and the look-back is tens.
    AimCursor cur = makeCursor();
    turnAbout(cur, kTurnAcross, 7.5f);
    const int aimed = cur.col();
    for (int i = 0; i < 20; ++i) cur.turn(kStill, kDt, tick());  // 200 ms looking at it
    cur.release(tick(), 60);
    TEST_ASSERT_EQUAL(aimed, cur.col());
}

void test_hysteresis_holds_the_cell_past_the_boundary(void) {
    AimCursor cur   = makeCursor(0.15f);
    const int start = cur.col();

    // Half a cell is the boundary; 0.6 of one is past it but inside the band.
    turnAbout(cur, kTurnAcross, 2.5f * 0.60f);
    TEST_ASSERT_EQUAL(start, cur.col());

    // 0.70 of a cell is past the band, and it gives.
    turnAbout(cur, kTurnAcross, 2.5f * 0.10f);
    TEST_ASSERT_EQUAL(start + 1, cur.col());
}

void test_tremor_on_a_boundary_does_not_dither(void) {
    // Hysteresis prevents this failure. Creep up on the line until the cell
    // gives, the worst place to be parked, then shake a quarter of a degree
    // either way. That is well above the deadband and far below a deliberate
    // move.
    AimCursor cur = makeCursor(0.15f);

    bool gave = false;
    for (int i = 0; i < 500 && !gave; ++i) gave = cur.turn(kTurnAcross * 2.0f, kDt, tick());
    TEST_ASSERT_TRUE(gave);

    const int settled = cur.col();
    int       changes = 0;
    for (int i = 0; i < 400; ++i)
        if (cur.turn(kTurnAcross * ((i % 2) ? 25.0f : -25.0f), kDt, tick())) ++changes;

    TEST_ASSERT_EQUAL(0, changes);
    TEST_ASSERT_EQUAL(settled, cur.col());
}

void test_a_fast_sweep_lands_where_the_hand_is(void) {
    // Hysteresis must not turn into a rate limit: one big move goes all the way
    // in one sample, not one cell per frame.
    AimCursor cur = makeCursor();
    TEST_ASSERT_TRUE(cur.turn(kTurnAcross * -2500.0f, kDt, tick()));  // 25 degrees in a sample
    TEST_ASSERT_EQUAL(0, cur.col());
    TEST_ASSERT_TRUE(cur.turn(kTurnAcross * 5000.0f, kDt, tick()));
    TEST_ASSERT_EQUAL(kCols - 1, cur.col());
}

void test_the_cursor_stays_on_the_board_and_turns_back_at_once(void) {
    AimCursor cur = makeCursor();
    for (int i = 0; i < 200; ++i) {
        cur.turn(kTurnAcross * 300.0f + kTurnDown * 300.0f, kDt, tick());  // three degrees a sample, both axes
        TEST_ASSERT_TRUE(cur.col() >= 0 && cur.col() < kCols);
        TEST_ASSERT_TRUE(cur.row() >= 0 && cur.row() < kRows);
        TEST_ASSERT_TRUE(cur.leanX() >= -0.5f && cur.leanX() <= 0.5f);
        TEST_ASSERT_TRUE(cur.leanY() >= -0.5f && cur.leanY() <= 0.5f);
    }
    TEST_ASSERT_EQUAL(kCols - 1, cur.col());
    TEST_ASSERT_EQUAL(kRows - 1, cur.row());

    // Two seconds of turning past the edge must not wind anything up: coming
    // back costs what reversing costs anywhere, a cell and the band.
    turnAbout(cur, kTurnAcross, -(2.5f * 1.3f + 0.05f));
    TEST_ASSERT_EQUAL(kCols - 2, cur.col());
}

void test_the_lean_reaches_the_edge_as_the_cell_gives(void) {
    // The lean shows that a hold is tracked. A still cursor would look like
    // dropped input.
    AimCursor cur = makeCursor(0.15f);
    turnAbout(cur, kTurnAcross, 2.5f * 0.60f);
    TEST_ASSERT_EQUAL(kCols / 2, cur.col());
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.5f, cur.leanX());  // hard against the edge
}

void test_a_gap_in_the_samples_is_not_a_turn(void) {
    // Another app had the sensor, or the tick fell behind: one sample after a
    // long gap says nothing about the interval, and integrating a rate across
    // it would fling the cursor.
    AimCursor cur = makeCursor();
    TEST_ASSERT_FALSE(cur.turn(kTurnAcross * 50.0f, 0.5f, tick()));
    TEST_ASSERT_EQUAL(kCols / 2, cur.col());
    TEST_ASSERT_FALSE(cur.turn(kTurnAcross * 50.0f, 0.0f, tick()));
    TEST_ASSERT_EQUAL(kCols / 2, cur.col());
}

// -----------------------------------------------------------------------------
//  Drift
// -----------------------------------------------------------------------------
void test_a_gyro_bias_does_not_creep_the_cursor(void) {
    // A MEMS gyro at rest does not read zero. Left in, half a degree a second
    // walks the cursor a cell every five seconds of holding the button.
    const Vec3 bias{0.4f, -0.6f, 0.2f};
    AimCursor  cur = makeCursor();
    cur.release(tick(), 0);

    // Held still with the button up for two seconds: the zero is learned.
    for (int i = 0; i < 200; ++i) cur.turn(bias, kDt, tick());
    TEST_ASSERT_TRUE(cur.biasKnown());
    TEST_ASSERT_FLOAT_WITHIN(0.05f, bias.y, cur.bias().y);

    // Then a long, still hold.
    cur.grab(tick());
    const int col = cur.col(), row = cur.row();
    for (int i = 0; i < 1000; ++i) cur.turn(bias, kDt, tick());  // ten seconds
    TEST_ASSERT_EQUAL(col, cur.col());
    TEST_ASSERT_EQUAL(row, cur.row());
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.0f, cur.leanX());
}

void test_before_the_bias_is_known_the_deadband_holds_it(void) {
    // A fresh cursor has learned nothing. A bias under the deadband must still
    // not move it: that is what the deadband is for.
    AimCursor cur = makeCursor();
    const int col = cur.col();
    for (int i = 0; i < 1000; ++i) cur.turn(kTurnAcross * 0.8f, kDt, tick());
    TEST_ASSERT_EQUAL(col, cur.col());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, cur.leanX());
}

void test_a_move_is_not_learned_as_bias(void) {
    // The learning gate: a device being turned with the button up is not a
    // still device, and its rate must not be taken as the zero.
    AimCursor cur = makeCursor();
    cur.release(tick(), 0);
    for (int i = 0; i < 200; ++i) cur.turn(kTurnAcross * 30.0f, kDt, tick());
    TEST_ASSERT_FALSE(cur.biasKnown());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, cur.bias().y);
}

// -----------------------------------------------------------------------------
//  Acting on a press
// -----------------------------------------------------------------------------
void test_a_press_acts_on_where_you_aimed(void) {
    // Pressing the button shakes the device, and Click does not arrive until
    // the finger lifts. A tap engages the clutch for as long as it lasts, so
    // the answer is taken from the moment the finger landed.
    AimCursor cur = makeCursor();
    turnAbout(cur, kTurnAcross, -6.0f);
    for (int i = 0; i < 30; ++i) cur.turn(kStill, kDt, tick());
    cur.release(tick(), 60);
    const int aimed = cur.col();

    // The finger lands, and the clutch is in for the length of the tap.
    const uint32_t fingerLands = tick();
    cur.grab(fingerLands);
    // A thumb on the front face both pushes and torques a 20 gram stick.
    turnAbout(cur, kTurnAcross, -3.0f, 9);
    turnAbout(cur, kTurnDown, 4.0f, 9);
    TEST_ASSERT_NOT_EQUAL(aimed, cur.col());  // the jolt really does move it

    int col = -1, row = -1;
    cur.cellAt(fingerLands, col, row);
    TEST_ASSERT_EQUAL(aimed, col);
    TEST_ASSERT_EQUAL(kRows / 2, row);
}

void test_the_lookback_does_not_undo_a_deliberate_move(void) {
    // Aiming somewhere new and pressing has to land on the new cell. A player
    // looks before pressing, so a real move is hundreds of milliseconds old by
    // the time the button goes down.
    AimCursor cur = makeCursor();
    turnAbout(cur, kTurnAcross, -6.0f);
    turnAbout(cur, kTurnAcross, 12.0f);
    for (int i = 0; i < 30; ++i) cur.turn(kStill, kDt, tick());  // 300 ms of looking
    const int aimed = cur.col();

    int col = -1, row = -1;
    cur.cellAt(gNow - 90, col, row);  // a typical tap, looked back across
    TEST_ASSERT_EQUAL(aimed, col);
}

void test_the_lookback_degrades_to_an_older_cell_not_a_wrong_one(void) {
    AimCursor cur = makeCursor();
    turnAbout(cur, kTurnAcross, -14.0f, 1);
    const uint32_t early = gNow;
    for (int i = 1; i <= 16; ++i) turnAbout(cur, kTurnAcross, 2.6f, 1);
    TEST_ASSERT_NOT_EQUAL(0, cur.col());

    // Far more changes than an eight-deep ring holds: the cell selected at
    // `early` has fallen off the end. The answer must still be a cell from the
    // past rather than the one the disturbance left it on.
    int col = -1, row = -1;
    cur.cellAt(early, col, row);
    TEST_ASSERT_NOT_EQUAL(cur.col(), col);
    TEST_ASSERT_TRUE(col >= 0 && col < kCols);
}

void test_select_makes_the_display_agree_with_the_action(void) {
    AimCursor cur = makeCursor();
    turnAbout(cur, kTurnAcross, -6.0f);
    const int aimed = cur.col();
    turnAbout(cur, kTurnAcross, -3.0f, 9);
    TEST_ASSERT_NOT_EQUAL(aimed, cur.col());

    cur.select(aimed, 4, tick());
    TEST_ASSERT_EQUAL(aimed, cur.col());
    TEST_ASSERT_EQUAL(4, cur.row());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, cur.leanX());

    // The selection also goes into the history.
    int col = -1, row = -1;
    cur.cellAt(gNow, col, row);
    TEST_ASSERT_EQUAL(aimed, col);
    TEST_ASSERT_EQUAL(4, row);

    cur.select(999, -3, tick());  // clamped, never off the board
    TEST_ASSERT_EQUAL(kCols - 1, cur.col());
    TEST_ASSERT_EQUAL(0, cur.row());

    // The next turn starts from the selected cell, not from wherever the wrist
    // had wandered to.
    turnAbout(cur, kTurnAcross, -2.5f);
    TEST_ASSERT_EQUAL(kCols - 2, cur.col());
}

void test_a_new_board_forgets_the_trail(void) {
    // Those cells were selected on another board, so a press is not answered
    // from them.
    AimCursor cur = makeCursor();
    turnAbout(cur, kTurnAcross, -6.0f);
    const uint32_t before = gNow;

    cur.reset(tick());
    int col = -1, row = -1;
    cur.cellAt(before, col, row);
    TEST_ASSERT_EQUAL(cur.col(), col);
    TEST_ASSERT_EQUAL(cur.row(), row);
    TEST_ASSERT_FALSE(cur.held());
}

// -----------------------------------------------------------------------------
//  sample(): the games' IMU loop
// -----------------------------------------------------------------------------
namespace {

/// Centred, with the clutch up.
AimCursor idleCursor() {
    AimCursor cur = makeCursor();
    cur.release(tick(), 0);
    return cur;
}

}  // namespace

void test_sample_grabs_while_a_is_down_and_lets_go_when_it_is_up(void) {
    AimCursor cur = idleCursor();
    uint32_t  us  = 1000;
    cur.sample(kStill, us += 10000, /*aDown*/ true, /*mayGrab*/ true, tick());
    TEST_ASSERT_TRUE(cur.held());
    // Also the release a chord swallowed: no Click arrives, only A going up.
    cur.sample(kStill, us += 10000, /*aDown*/ false, /*mayGrab*/ true, tick());
    TEST_ASSERT_FALSE(cur.held());
}

void test_sample_does_not_grab_when_the_app_says_no(void) {
    // A finished board, or the setup screen.
    AimCursor cur = idleCursor();
    cur.sample(kStill, 20000, /*aDown*/ true, /*mayGrab*/ false, tick());
    TEST_ASSERT_FALSE(cur.held());
}

void test_sample_measures_the_interval_across_the_clock_wrap(void) {
    // micros() wraps every 71 minutes. A signed difference reads the sample
    // after the wrap as a huge interval and throws the cursor to the edge.
    AimCursor cur = idleCursor();
    uint32_t  us  = 0xFFFFFFFFu - 45000u;
    cur.sample(kStill, us, /*aDown*/ true, /*mayGrab*/ true, tick());
    // Ten 10 ms samples at 100 deg/s: ten degrees, so four cells.
    for (int i = 0; i < 10; ++i)
        cur.sample(kTurnAcross * 100.0f, us += 10000u, true, true, tick());
    TEST_ASSERT_EQUAL(kCols / 2 + 4, cur.col());
}

void test_a_press_is_answered_from_before_the_switch_closed(void) {
    // The switch closes after the thumb has already tilted the case, so a move
    // in the last kPressLeadMs before the press is the press's own shake.
    AimCursor cur    = makeCursor();
    const int before = cur.col();
    turnAbout(cur, kTurnAcross, 10.0f, /*steps*/ 1);
    const uint32_t now = tick();   // the press registers 10 ms after the move
    int col = -1, row = -1;
    cur.cellAtPress(/*heldMs*/ 0, now, col, row);
    TEST_ASSERT_EQUAL(before, col);
}

// -----------------------------------------------------------------------------
int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_opening_move_is_always_safe);
    RUN_TEST(test_opening_move_clears_its_whole_neighbourhood);
    RUN_TEST(test_mine_count_is_exact_and_counts_agree);
    RUN_TEST(test_more_mines_than_fit_is_clamped_not_hung);
    RUN_TEST(test_a_seed_is_the_board);

    RUN_TEST(test_flood_stops_at_the_numbers);
    RUN_TEST(test_a_flag_stops_a_reveal_and_a_flood);
    RUN_TEST(test_flag_count_tracks_both_ways);
    RUN_TEST(test_hitting_a_mine_ends_it_and_shows_the_board);
    RUN_TEST(test_a_finished_board_takes_no_more_moves);

    RUN_TEST(test_the_win_is_exactly_the_last_safe_cell);

    RUN_TEST(test_chord_waits_until_the_flags_account_for_the_number);
    RUN_TEST(test_chord_on_a_wrong_flag_detonates);
    RUN_TEST(test_a_press_on_a_number_is_a_chord);

    RUN_TEST(test_the_cursor_goes_to_the_low_side);
    RUN_TEST(test_nothing_moves_while_the_clutch_is_up);
    RUN_TEST(test_a_release_freezes_on_the_cell_before_the_finger_came_off);
    RUN_TEST(test_a_release_keeps_a_move_that_was_finished);
    RUN_TEST(test_hysteresis_holds_the_cell_past_the_boundary);
    RUN_TEST(test_tremor_on_a_boundary_does_not_dither);
    RUN_TEST(test_a_fast_sweep_lands_where_the_hand_is);
    RUN_TEST(test_the_cursor_stays_on_the_board_and_turns_back_at_once);
    RUN_TEST(test_the_lean_reaches_the_edge_as_the_cell_gives);
    RUN_TEST(test_a_gap_in_the_samples_is_not_a_turn);

    RUN_TEST(test_a_gyro_bias_does_not_creep_the_cursor);
    RUN_TEST(test_before_the_bias_is_known_the_deadband_holds_it);
    RUN_TEST(test_a_move_is_not_learned_as_bias);

    RUN_TEST(test_a_press_acts_on_where_you_aimed);
    RUN_TEST(test_the_lookback_does_not_undo_a_deliberate_move);
    RUN_TEST(test_the_lookback_degrades_to_an_older_cell_not_a_wrong_one);
    RUN_TEST(test_select_makes_the_display_agree_with_the_action);
    RUN_TEST(test_a_new_board_forgets_the_trail);

    RUN_TEST(test_sample_grabs_while_a_is_down_and_lets_go_when_it_is_up);
    RUN_TEST(test_sample_does_not_grab_when_the_app_says_no);
    RUN_TEST(test_sample_measures_the_interval_across_the_clock_wrap);
    RUN_TEST(test_a_press_is_answered_from_before_the_switch_closed);

    return UNITY_END();
}
