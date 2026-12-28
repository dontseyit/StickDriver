#include "mathx/Minefield.h"

namespace sd {

namespace {

/// The blank handed back for a cell off the board. Const, so nothing can write
/// through it and invent a cell outside the grid.
const Minefield::Cell kNowhere{};

int clampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

}  // namespace

// -----------------------------------------------------------------------------
//  Setup
// -----------------------------------------------------------------------------
void Minefield::begin(int cols, int rows, int mines, uint32_t seed) {
    _cols = clampInt(cols, 2, kMaxCols);
    _rows = clampInt(rows, 2, kMaxRows);

    // The opening 3x3 stays clear, which caps the mines a board of this size
    // can hold. A request for more is clamped.
    const int cells = _cols * _rows;
    _mines = clampInt(mines, 1, cells - 9 > 1 ? cells - 9 : 1);

    for (int i = 0; i < cells; ++i) _cell[i] = Cell{};

    _flags        = 0;
    _safeRevealed = 0;
    _blownCol     = -1;
    _blownRow     = -1;
    _rngState     = seed ? seed : 1u;  // xorshift is stuck at zero
    _state        = State::Fresh;
}

uint32_t Minefield::rng() {
    _rngState ^= _rngState << 13;
    _rngState ^= _rngState >> 17;
    _rngState ^= _rngState << 5;
    return _rngState;
}

const Minefield::Cell& Minefield::at(int col, int row) const {
    return inBounds(col, row) ? _cell[idx(col, row)] : kNowhere;
}

// -----------------------------------------------------------------------------
//  Laying the mines
// -----------------------------------------------------------------------------
void Minefield::place(int safeCol, int safeRow) {
    // Gather every cell outside the opening 3x3, then shuffle that pool.
    // Drawing random positions and retrying on a collision slows on a dense
    // board, where the last few mines spend most of their draws on taken cells.
    int pool = 0;
    for (int r = 0; r < _rows; ++r) {
        for (int c = 0; c < _cols; ++c) {
            const int dc = c - safeCol, dr = r - safeRow;
            if (dc >= -1 && dc <= 1 && dr >= -1 && dr <= 1) continue;
            _scratch[pool++] = static_cast<uint16_t>(idx(c, r));
        }
    }

    int want = _mines;
    if (want > pool) want = pool;  // only on a board the opening 3x3 covers

    // Partial Fisher-Yates: only the first `want` positions have to be settled.
    for (int i = 0; i < want; ++i) {
        const int j = i + static_cast<int>(rng() % static_cast<uint32_t>(pool - i));
        const uint16_t t = _scratch[i];
        _scratch[i] = _scratch[j];
        _scratch[j] = t;
        _cell[_scratch[i]].mine = 1;
    }
    _mines = want;

    countNeighbours();
}

void Minefield::countNeighbours() {
    for (int r = 0; r < _rows; ++r) {
        for (int c = 0; c < _cols; ++c) {
            if (_cell[idx(c, r)].mine) continue;
            int n = 0;
            for (int dr = -1; dr <= 1; ++dr)
                for (int dc = -1; dc <= 1; ++dc)
                    if ((dc || dr) && inBounds(c + dc, r + dr) &&
                        _cell[idx(c + dc, r + dr)].mine)
                        ++n;
            _cell[idx(c, r)].mines = static_cast<uint8_t>(n);
        }
    }
}

// -----------------------------------------------------------------------------
//  Opening cells
// -----------------------------------------------------------------------------
void Minefield::openAt(int col, int row) {
    // Iterative, because a blank region on a sparse board can be most of the
    // grid. That many call frames would overflow a task stack shared with the
    // display.
    int top = 0;

    Cell& start = _cell[idx(col, row)];
    start.revealed = 1;
    ++_safeRevealed;
    _scratch[top++] = static_cast<uint16_t>(idx(col, row));

    // Bound: a cell is marked revealed before it is pushed and nothing clears
    // that, so no cell can be pushed twice and top cannot exceed the number of
    // cells. The array holds kMaxCells.
    while (top > 0) {
        const int i = _scratch[--top];
        // A number stops the flood. The flood turns over the blank interior of
        // a region and the numbers around its edge.
        if (_cell[i].mines != 0) continue;

        const int c = i % _cols;
        const int r = i / _cols;
        for (int dr = -1; dr <= 1; ++dr) {
            for (int dc = -1; dc <= 1; ++dc) {
                if (!dc && !dr) continue;
                const int nc = c + dc, nr = r + dr;
                if (!inBounds(nc, nr)) continue;
                Cell& n = _cell[idx(nc, nr)];
                // A flag stops the flood, as it stops a press. The game does
                // not overrule the player's flag.
                if (n.revealed || n.flagged || n.mine) continue;
                n.revealed = 1;
                ++_safeRevealed;
                _scratch[top++] = static_cast<uint16_t>(idx(nc, nr));
            }
        }
    }

    if (remaining() == 0) {
        _state = State::Won;
        // Flag what is left. Every unflagged cell left is a mine, and leaving
        // them bare would make a won board look unfinished.
        for (int i = 0; i < _cols * _rows; ++i)
            if (_cell[i].mine && !_cell[i].flagged) _cell[i].flagged = 1;
        _flags = _mines;
    }
}

void Minefield::loseAt(int col, int row) {
    _state    = State::Lost;
    _blownCol = col;
    _blownRow = row;
    for (int i = 0; i < _cols * _rows; ++i)
        if (_cell[i].mine) _cell[i].revealed = 1;
}

// -----------------------------------------------------------------------------
//  Moves
// -----------------------------------------------------------------------------
bool Minefield::reveal(int col, int row) {
    if (over() || !inBounds(col, row)) return true;

    Cell& cell = _cell[idx(col, row)];
    if (cell.flagged) return true;
    if (cell.revealed) return chord(col, row);

    if (_state == State::Fresh) {
        place(col, row);
        _state = State::Playing;
    }

    if (cell.mine) {
        loseAt(col, row);
        return false;
    }

    openAt(col, row);
    return true;
}

bool Minefield::chord(int col, int row) {
    if (over() || !inBounds(col, row)) return true;

    const Cell here = _cell[idx(col, row)];
    if (!here.revealed || here.mines == 0) return true;

    int flagged = 0;
    for (int dr = -1; dr <= 1; ++dr)
        for (int dc = -1; dc <= 1; ++dc)
            if ((dc || dr) && at(col + dc, row + dr).flagged) ++flagged;

    // The flags do not account for the number yet, so the chord does nothing.
    // It never guesses at the missing flags.
    if (flagged != here.mines) return true;

    for (int dr = -1; dr <= 1; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
            if (!dc && !dr) continue;
            const int nc = col + dc, nr = row + dr;
            if (!inBounds(nc, nr)) continue;
            const Cell& n = _cell[idx(nc, nr)];
            if (n.revealed || n.flagged) continue;
            // The mine check runs here without going through reveal(). The
            // neighbour is unrevealed by the test above, so it cannot chord,
            // and the board is already laid.
            if (n.mine) {
                loseAt(nc, nr);
                return false;
            }
            openAt(nc, nr);
            if (over()) return true;  // the chord finished the board
        }
    }
    return true;
}

void Minefield::toggleFlag(int col, int row) {
    if (over() || !inBounds(col, row)) return;
    Cell& cell = _cell[idx(col, row)];
    if (cell.revealed) return;
    cell.flagged = cell.flagged ? 0 : 1;
    _flags += cell.flagged ? 1 : -1;
}

}  // namespace sd
