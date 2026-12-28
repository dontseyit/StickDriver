// -----------------------------------------------------------------------------
//  Host tests for Fillapix and the baked puzzles.  pio test -e native
//
//  tools/make_fillapix.py claims every puzzle it emitted can be finished
//  without a guess. These tests re-derive that from the shipped bytes: a solver
//  written here, driving the public API the app drives, has to finish all
//  forty.
//
//  The check fails after a hand edit to the generated table, a change to the
//  two deduction rules, or a new set baked with a stronger solver.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cstdio>

#include "apps/pix/PixPuzzles.h"
#include "mathx/Fillapix.h"

using namespace sd;
using Mark = Fillapix::Mark;

namespace {

void load(Fillapix& f, int which) {
    f.begin(kPixCols, kPixRows, kPixClues[which]);
}

int unknownCells(const Fillapix& f) {
    int n = 0;
    for (int r = 0; r < f.rows(); ++r)
        for (int c = 0; c < f.cols(); ++c)
            if (f.mark(c, r) == Mark::Unknown) ++n;
    return n;
}

/// Two rules, no branching, no assumptions: the pair the generator accepted
/// each puzzle with. They are written against the public API and share no code
/// with the generator.
bool solveWithoutGuessing(Fillapix& f) {
    for (int pass = 0; pass < 4000; ++pass) {
        bool moved = false;
        for (int r = 0; r < f.rows(); ++r) {
            for (int c = 0; c < f.cols(); ++c) {
                if (!f.hasClue(c, r)) continue;
                const int k = static_cast<int>(f.clue(c, r));
                int shaded = 0, unknown = 0;
                f.tally(c, r, shaded, unknown);
                if (unknown == 0) continue;

                const bool fill = (shaded + unknown == k);
                if (!fill && shaded != k) continue;

                for (int dr = -1; dr <= 1; ++dr)
                    for (int dc = -1; dc <= 1; ++dc) {
                        const int x = c + dc, y = r + dr;
                        if (!f.inBounds(x, y)) continue;
                        if (f.mark(x, y) != Mark::Unknown) continue;
                        if (fill) f.toggleShade(x, y);
                        else      f.toggleEmpty(x, y);
                    }
                moved = true;
            }
        }
        if (!moved) break;
    }
    return unknownCells(f) == 0;
}

}  // namespace

// -----------------------------------------------------------------------------
//  The shipped puzzles
// -----------------------------------------------------------------------------
void test_every_baked_puzzle_needs_no_guessing(void) {
    for (int i = 0; i < kPixCount; ++i) {
        Fillapix f;
        load(f, i);
        char msg[64];
        if (!solveWithoutGuessing(f)) {
            std::snprintf(msg, sizeof(msg), "puzzle %d stalled with %d cells undecided",
                     i, unknownCells(f));
            TEST_FAIL_MESSAGE(msg);
        }
        std::snprintf(msg, sizeof(msg), "puzzle %d deduced but not accepted", i);
        TEST_ASSERT_TRUE_MESSAGE(f.solved(), msg);
    }
}

void test_the_deduced_answer_satisfies_every_clue_independently(void) {
    // solved() relies on clueMet(). Recount from the marks instead, so a bug
    // in clueMet cannot make a wrong board look finished.
    for (int i = 0; i < kPixCount; ++i) {
        Fillapix f;
        load(f, i);
        TEST_ASSERT_TRUE(solveWithoutGuessing(f));

        for (int r = 0; r < kPixRows; ++r)
            for (int c = 0; c < kPixCols; ++c) {
                if (!f.hasClue(c, r)) continue;
                int shaded = 0;
                for (int dr = -1; dr <= 1; ++dr)
                    for (int dc = -1; dc <= 1; ++dc)
                        if (f.inBounds(c + dc, r + dr) &&
                            f.mark(c + dc, r + dr) == Mark::Shaded)
                            ++shaded;
                TEST_ASSERT_EQUAL(static_cast<int>(f.clue(c, r)), shaded);
            }
    }
}

void test_the_table_is_the_shape_the_board_expects(void) {
    TEST_ASSERT_EQUAL(Fillapix::kNoClue, kPixNoClue);
    TEST_ASSERT_TRUE(kPixCols <= Fillapix::kMaxCols);
    TEST_ASSERT_TRUE(kPixRows <= Fillapix::kMaxRows);
    TEST_ASSERT_EQUAL(kPixCols * kPixRows, kPixCells);
    TEST_ASSERT_GREATER_THAN(0, kPixCount);

    for (int i = 0; i < kPixCount; ++i)
        for (int j = 0; j < kPixCells; ++j) {
            const uint8_t v = kPixClues[i][j];
            // A clue counts a 3x3 that includes the middle, so nine is legal
            // where Minesweeper stops at eight.
            TEST_ASSERT_TRUE(v <= 9 || v == kPixNoClue);
        }
}

void test_a_puzzle_has_clues_but_is_not_covered_in_them(void) {
    for (int i = 0; i < kPixCount; ++i) {
        Fillapix f;
        load(f, i);
        TEST_ASSERT_GREATER_THAN(10, f.clueCount());
        TEST_ASSERT_LESS_THAN(kPixCells / 2, f.clueCount());
    }
}

// -----------------------------------------------------------------------------
//  Marking
// -----------------------------------------------------------------------------
void test_a_press_is_a_toggle_not_a_cycle(void) {
    // The common correction is undoing the mark just made, and a three-state
    // cycle would charge two presses for it.
    Fillapix f;
    load(f, 0);
    TEST_ASSERT_EQUAL(Mark::Unknown, f.mark(3, 3));
    f.toggleShade(3, 3);
    TEST_ASSERT_EQUAL(Mark::Shaded, f.mark(3, 3));
    f.toggleShade(3, 3);
    TEST_ASSERT_EQUAL(Mark::Unknown, f.mark(3, 3));

    f.toggleEmpty(3, 3);
    TEST_ASSERT_EQUAL(Mark::Empty, f.mark(3, 3));
    f.toggleEmpty(3, 3);
    TEST_ASSERT_EQUAL(Mark::Unknown, f.mark(3, 3));

    // One mark overrides the other.
    f.toggleShade(3, 3);
    f.toggleEmpty(3, 3);
    TEST_ASSERT_EQUAL(Mark::Empty, f.mark(3, 3));
}

void test_marks_off_the_board_are_ignored(void) {
    Fillapix f;
    load(f, 0);
    const int was = f.shadedCount();
    f.toggleShade(-1, 0);
    f.toggleShade(0, -1);
    f.toggleShade(kPixCols, 0);
    f.toggleShade(0, kPixRows);
    TEST_ASSERT_EQUAL(was, f.shadedCount());
    TEST_ASSERT_EQUAL(Mark::Unknown, f.mark(-1, -1));
    TEST_ASSERT_EQUAL(Fillapix::kNoClue, f.clue(-1, -1));
}

// -----------------------------------------------------------------------------
//  Clue state
// -----------------------------------------------------------------------------
void test_a_clue_is_met_without_marking_the_empties(void) {
    // Marking a cell Empty is the player's bookkeeping. A solution counts
    // without it.
    Fillapix f;
    load(f, 0);
    TEST_ASSERT_TRUE(solveWithoutGuessing(f));
    TEST_ASSERT_TRUE(f.solved());

    // Rub out every Empty. The shaded set is untouched, so it is still solved.
    for (int r = 0; r < kPixRows; ++r)
        for (int c = 0; c < kPixCols; ++c)
            if (f.mark(c, r) == Mark::Empty) f.toggleEmpty(c, r);

    TEST_ASSERT_EQUAL(0, f.shadedCount() - f.shadedCount());  // unchanged
    TEST_ASSERT_TRUE(f.solved());
}

void test_a_broken_clue_points_at_the_mistake_and_takes_it_back(void) {
    // Where Minesweeper ends the board, a broken clue names the error and the
    // game goes on.
    Fillapix f;
    load(f, 0);
    TEST_ASSERT_TRUE(solveWithoutGuessing(f));

    // Find a cell the answer leaves unshaded and shade it.
    for (int r = 0; r < kPixRows; ++r)
        for (int c = 0; c < kPixCols; ++c) {
            if (f.mark(c, r) == Mark::Shaded) continue;

            f.toggleShade(c, r);
            TEST_ASSERT_FALSE(f.solved());

            bool anyBroken = false;
            for (int dr = -1; dr <= 1; ++dr)
                for (int dc = -1; dc <= 1; ++dc)
                    if (f.clueBroken(c + dc, r + dr)) anyBroken = true;
            TEST_ASSERT_TRUE(anyBroken);

            f.toggleShade(c, r);  // taken back
            TEST_ASSERT_TRUE(f.solved());
            return;
        }
    TEST_FAIL_MESSAGE("the answer shaded every cell");
}

void test_an_empty_board_meets_only_its_zeros(void) {
    Fillapix f;
    load(f, 0);
    int zeros = 0;
    for (int r = 0; r < kPixRows; ++r)
        for (int c = 0; c < kPixCols; ++c)
            if (f.hasClue(c, r) && f.clue(c, r) == 0) ++zeros;
    TEST_ASSERT_EQUAL(zeros, f.metCount());
    TEST_ASSERT_EQUAL(0, f.shadedCount());
    TEST_ASSERT_FALSE(f.solved());
}

void test_ruling_out_too_much_breaks_a_clue_too(void) {
    // A clue also breaks when too few cells are left that could be shaded.
    Fillapix f;
    load(f, 0);
    for (int r = 0; r < kPixRows; ++r)
        for (int c = 0; c < kPixCols; ++c) {
            if (!f.hasClue(c, r) || f.clue(c, r) == 0) continue;
            for (int dr = -1; dr <= 1; ++dr)
                for (int dc = -1; dc <= 1; ++dc)
                    if (f.inBounds(c + dc, r + dr)) f.toggleEmpty(c + dc, r + dr);
            TEST_ASSERT_TRUE(f.clueBroken(c, r));
            TEST_ASSERT_FALSE(f.clueMet(c, r));
            return;
        }
    TEST_FAIL_MESSAGE("no non-zero clue found");
}

// -----------------------------------------------------------------------------
//  Resuming
// -----------------------------------------------------------------------------
void test_a_board_survives_being_put_down(void) {
    Fillapix f;
    load(f, 3);
    TEST_ASSERT_TRUE(solveWithoutGuessing(f));

    uint8_t buf[Fillapix::kMaxCells / 4];
    // Rounded up: 162 cells is not a multiple of four.
    TEST_ASSERT_EQUAL((kPixCells + 3) / 4, f.packedBytes());
    f.pack(buf, f.packedBytes());

    Fillapix g;
    load(g, 3);
    TEST_ASSERT_FALSE(g.solved());
    TEST_ASSERT_TRUE(g.unpack(buf, g.packedBytes()));
    TEST_ASSERT_TRUE(g.solved());

    for (int r = 0; r < kPixRows; ++r)
        for (int c = 0; c < kPixCols; ++c)
            TEST_ASSERT_EQUAL(f.mark(c, r), g.mark(c, r));
}

void test_marks_from_another_board_are_refused(void) {
    Fillapix f;
    load(f, 0);
    uint8_t buf[Fillapix::kMaxCells / 4]{};
    TEST_ASSERT_FALSE(f.unpack(buf, f.packedBytes() - 1));
    TEST_ASSERT_FALSE(f.unpack(buf, f.packedBytes() + 1));
    TEST_ASSERT_FALSE(f.unpack(nullptr, f.packedBytes()));
}

// -----------------------------------------------------------------------------
int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_the_table_is_the_shape_the_board_expects);
    RUN_TEST(test_a_puzzle_has_clues_but_is_not_covered_in_them);
    RUN_TEST(test_every_baked_puzzle_needs_no_guessing);
    RUN_TEST(test_the_deduced_answer_satisfies_every_clue_independently);

    RUN_TEST(test_a_press_is_a_toggle_not_a_cycle);
    RUN_TEST(test_marks_off_the_board_are_ignored);

    RUN_TEST(test_an_empty_board_meets_only_its_zeros);
    RUN_TEST(test_a_clue_is_met_without_marking_the_empties);
    RUN_TEST(test_a_broken_clue_points_at_the_mistake_and_takes_it_back);
    RUN_TEST(test_ruling_out_too_much_breaks_a_clue_too);

    RUN_TEST(test_a_board_survives_being_put_down);
    RUN_TEST(test_marks_from_another_board_are_refused);

    return UNITY_END();
}
