#pragma once
// -----------------------------------------------------------------------------
//  Minefield: the rules of Minesweeper, with no screen and no sensor.
//
//  It is hardware-free, so `pio test -e native` checks every rule on the host:
//  that the opening move is always safe, that a flood stops at the numbers,
//  that a win is exactly "every cell that is not a mine", and that the flood
//  cannot run off the end of its own stack.
//
//  The mines are laid on the first reveal, so the opening move cannot hit one.
//  The whole 3x3 around that cell is excluded, not only the cell, so the first
//  reveal opens a region instead of a lone number.
//
//  A board may need a guess, as Minesweeper's boards have since 1990. A
//  guarantee against one needs a constraint solver run to fixpoint over every
//  candidate board. It would go behind place(), and nothing above this file
//  would change.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

class Minefield {
public:
    // Bounds the arrays below. The panel cannot show more, and the fixed cap
    // keeps the class free of allocation.
    static constexpr int kMaxCols  = 20;
    static constexpr int kMaxRows  = 12;
    static constexpr int kMaxCells = kMaxCols * kMaxRows;

    /// Fresh means the mines have not been laid yet, which is what makes the
    /// first reveal safe.
    enum class State : uint8_t { Fresh, Playing, Won, Lost };

    struct Cell {
        uint8_t mines    : 4;  ///< adjacent mines, 0-8
        uint8_t mine     : 1;
        uint8_t revealed : 1;
        uint8_t flagged  : 1;
    };

    /// Sizes the board and forgets everything. `mines` is clamped to what fits
    /// outside the opening 3x3, so asking for more places fewer.
    void begin(int cols, int rows, int mines, uint32_t seed);

    // -- moves ---------------------------------------------------------------
    /// The player's reveal. The first one lays the mines.
    ///
    /// A press on a cell that is already a number chords instead; see chord().
    /// Two buttons then cover the game: the press means "act on this cell" and
    /// the cell decides which act.
    ///
    /// Returns false when the move hit a mine. A winning move returns true, so
    /// ask state() for a win.
    bool reveal(int col, int row);

    /// Minesweeper's middle click: reveals every unflagged neighbour of a
    /// number whose flags already account for it. A solved number then takes
    /// one press instead of eight.
    ///
    /// A chord is not a safe move. Flags are the player's claim about the
    /// board, not the board's own, so a chord on a wrong one detonates as a
    /// press on the mine does. Returns what reveal() returns.
    bool chord(int col, int row);

    /// Flags also protect a cell from a mis-aimed reveal, which matters more
    /// when the cursor is a wrist than when it is a mouse.
    void toggleFlag(int col, int row);

    // -- board ---------------------------------------------------------------
    int  cols() const { return _cols; }
    int  rows() const { return _rows; }
    bool inBounds(int col, int row) const {
        return col >= 0 && row >= 0 && col < _cols && row < _rows;
    }
    /// Out of bounds returns a blank cell rather than reading past the array,
    /// so draw code can walk a margin without a special case at every edge.
    const Cell& at(int col, int row) const;

    State state() const   { return _state; }
    bool  over() const    { return _state == State::Won || _state == State::Lost; }
    int   mines() const   { return _mines; }
    int   flags() const   { return _flags; }
    /// Mines less flags placed. It goes negative when the player over-flags.
    /// That is information about their reading of the board, not an error.
    int   minesLeft() const { return _mines - _flags; }
    /// Safe cells still to be turned over. Zero is the win.
    int   remaining() const { return _cols * _rows - _mines - _safeRevealed; }

    /// Which cell ended it, for the losing screen. -1 until one does.
    int blownCol() const { return _blownCol; }
    int blownRow() const { return _blownRow; }

private:
    uint32_t rng();
    void     place(int safeCol, int safeRow);
    void     openAt(int col, int row);
    void     countNeighbours();
    void     loseAt(int col, int row);
    int      idx(int col, int row) const { return row * _cols + col; }

    Cell _cell[kMaxCells]{};

    /// Serves two uses, never both at once: the pool of cells eligible for a
    /// mine while place() runs, and the flood's stack while openAt() does. It
    /// is a member so the iterative flood does not put half a kilobyte in a
    /// call frame.
    uint16_t _scratch[kMaxCells]{};

    int      _cols = 0, _rows = 0, _mines = 0;
    int      _flags = 0, _safeRevealed = 0;
    int      _blownCol = -1, _blownRow = -1;
    uint32_t _rngState = 1;
    State    _state = State::Fresh;
};

}  // namespace sd
