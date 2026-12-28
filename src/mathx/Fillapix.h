#pragma once
// -----------------------------------------------------------------------------
//  Fillapix: the board and rules of a Fill-a-Pix puzzle.
//
//  The numbers count a neighbourhood as in Minesweeper, with two differences:
//
//    1. The 3x3 includes the cell itself, so a clue runs 0 to 9, not 0 to 8.
//    2. The player shades the cells the number counts instead of avoiding them.
//
//  There is no lose state. Minesweeper can deal a position where two cells are
//  equally likely and only one is safe. A shipped puzzle cannot, because each
//  was accepted only when a solver that never guesses finished it. See
//  tools/make_fillapix.py.
//
//  The class therefore has no mines to lay, no first-press protection, no
//  flood and no Lost state. A wrong cell is visible as a broken clue and can
//  be taken back.
//
//  An unmarked cell already means "not shaded". A solution is a set of shaded
//  cells and nothing else, so a clue is met when its 3x3 holds exactly its
//  number of them. Marking a cell Empty records a deduction the player has
//  made, so they do not make it twice. The puzzle finishes whether or not
//  they used it.
//
//  Hardware-free and unit-tested on the host.
// -----------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

namespace sd {

class Fillapix {
public:
    static constexpr int kMaxCols  = 24;
    static constexpr int kMaxRows  = 12;
    static constexpr int kMaxCells = kMaxCols * kMaxRows;

    /// What a cell holds when there is no number on it. Shared with the
    /// generated table, which the app static_asserts against.
    static constexpr uint8_t kNoClue = 15;

    /// The 3x3, counting the middle. Minesweeper counts eight, so only here
    /// can a clue read 9.
    static constexpr int kReach = 9;

    enum class Mark : uint8_t { Unknown = 0, Shaded = 1, Empty = 2 };

    /// `clues` is one byte per cell in row order and is not copied. It points
    /// at the generated table in flash and outlives every board made from it.
    void begin(int cols, int rows, const uint8_t* clues);

    bool ready() const { return _clues != nullptr; }

    // -- the player's marks --------------------------------------------------
    /// Shading is a toggle rather than a cycle: a third state would make the
    /// common correction take two presses.
    void toggleShade(int col, int row);
    void toggleEmpty(int col, int row);
    void clearMarks();

    // -- reading it ----------------------------------------------------------
    int  cols() const { return _cols; }
    int  rows() const { return _rows; }
    int  cells() const { return _cols * _rows; }
    bool inBounds(int col, int row) const {
        return col >= 0 && row >= 0 && col < _cols && row < _rows;
    }

    /// Out of bounds reads as Unknown and kNoClue, so drawing and counting can
    /// walk off the edge without a special case at every boundary.
    Mark    mark(int col, int row) const;
    uint8_t clue(int col, int row) const;
    bool    hasClue(int col, int row) const {
        return clue(col, row) != kNoClue;
    }

    /// Shaded and still-undecided cells within a clue's reach.
    void tally(int col, int row, int& shaded, int& unknown) const;

    /// A clue whose reach already holds exactly its number of shaded cells.
    bool clueMet(int col, int row) const;

    /// A clue that can no longer come out right: too many shaded within reach,
    /// or too few cells left unmarked to get there. It points at the mistake
    /// instead of ending the board, and it can be taken back.
    bool clueBroken(int col, int row) const;

    /// Every clue met. The game has no other ending.
    bool solved() const;

    int clueCount() const  { return _clueCount; }
    int metCount() const;
    int shadedCount() const;

    // -- resuming ------------------------------------------------------------
    /// Two bits a cell, so a 288-cell board packs into 72 bytes. Saving them
    /// lets a puzzle span several sittings.
    size_t packedBytes() const { return static_cast<size_t>((cells() + 3) / 4); }
    void   pack(uint8_t* out, size_t len) const;
    /// Refuses a buffer that is not exactly this board's size, so marks saved
    /// against a board of another size are not applied.
    bool   unpack(const uint8_t* in, size_t len);

private:
    int idx(int col, int row) const { return row * _cols + col; }

    const uint8_t* _clues = nullptr;   ///< flash, not owned
    uint8_t        _mark[kMaxCells]{};
    int            _cols = 0, _rows = 0;
    int            _clueCount = 0;
};

}  // namespace sd
