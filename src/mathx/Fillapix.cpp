#include "mathx/Fillapix.h"

namespace sd {

namespace {
int clampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
}  // namespace

void Fillapix::begin(int cols, int rows, const uint8_t* clues) {
    _cols  = clampInt(cols, 1, kMaxCols);
    _rows  = clampInt(rows, 1, kMaxRows);
    _clues = clues;

    clearMarks();

    _clueCount = 0;
    if (!_clues) return;
    for (int i = 0; i < cells(); ++i)
        if (_clues[i] != kNoClue) ++_clueCount;
}

void Fillapix::clearMarks() {
    for (int i = 0; i < kMaxCells; ++i) _mark[i] = static_cast<uint8_t>(Mark::Unknown);
}

// -----------------------------------------------------------------------------
//  Reading
// -----------------------------------------------------------------------------
Fillapix::Mark Fillapix::mark(int col, int row) const {
    if (!inBounds(col, row)) return Mark::Unknown;
    return static_cast<Mark>(_mark[idx(col, row)]);
}

uint8_t Fillapix::clue(int col, int row) const {
    if (!_clues || !inBounds(col, row)) return kNoClue;
    return _clues[idx(col, row)];
}

void Fillapix::tally(int col, int row, int& shaded, int& unknown) const {
    shaded  = 0;
    unknown = 0;
    for (int dr = -1; dr <= 1; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
            const int c = col + dc, r = row + dr;
            if (!inBounds(c, r)) continue;   // off the board is not a cell
            switch (mark(c, r)) {
                case Mark::Shaded:  ++shaded;  break;
                case Mark::Unknown: ++unknown; break;
                case Mark::Empty:              break;
            }
        }
    }
}

bool Fillapix::clueMet(int col, int row) const {
    const uint8_t k = clue(col, row);
    if (k == kNoClue) return false;
    int shaded = 0, unknown = 0;
    tally(col, row, shaded, unknown);
    return shaded == static_cast<int>(k);
}

bool Fillapix::clueBroken(int col, int row) const {
    const uint8_t k = clue(col, row);
    if (k == kNoClue) return false;
    int shaded = 0, unknown = 0;
    tally(col, row, shaded, unknown);
    // Either already past the number, or no longer able to reach it because too
    // much of the reach has been ruled out.
    return shaded > static_cast<int>(k) ||
           shaded + unknown < static_cast<int>(k);
}

bool Fillapix::solved() const {
    if (!_clues) return false;
    for (int r = 0; r < _rows; ++r)
        for (int c = 0; c < _cols; ++c)
            if (hasClue(c, r) && !clueMet(c, r)) return false;
    return true;
}

int Fillapix::metCount() const {
    int n = 0;
    for (int r = 0; r < _rows; ++r)
        for (int c = 0; c < _cols; ++c)
            if (hasClue(c, r) && clueMet(c, r)) ++n;
    return n;
}

int Fillapix::shadedCount() const {
    int n = 0;
    for (int i = 0; i < cells(); ++i)
        if (_mark[i] == static_cast<uint8_t>(Mark::Shaded)) ++n;
    return n;
}

// -----------------------------------------------------------------------------
//  Marking
// -----------------------------------------------------------------------------
void Fillapix::toggleShade(int col, int row) {
    if (!inBounds(col, row)) return;
    uint8_t& m = _mark[idx(col, row)];
    m = (m == static_cast<uint8_t>(Mark::Shaded))
            ? static_cast<uint8_t>(Mark::Unknown)
            : static_cast<uint8_t>(Mark::Shaded);
}

void Fillapix::toggleEmpty(int col, int row) {
    if (!inBounds(col, row)) return;
    uint8_t& m = _mark[idx(col, row)];
    m = (m == static_cast<uint8_t>(Mark::Empty))
            ? static_cast<uint8_t>(Mark::Unknown)
            : static_cast<uint8_t>(Mark::Empty);
}

// -----------------------------------------------------------------------------
//  Resuming
// -----------------------------------------------------------------------------
void Fillapix::pack(uint8_t* out, size_t len) const {
    if (!out || len < packedBytes()) return;
    for (size_t i = 0; i < len; ++i) out[i] = 0;
    for (int i = 0; i < cells(); ++i)
        out[i / 4] |= static_cast<uint8_t>((_mark[i] & 0x3) << ((i % 4) * 2));
}

bool Fillapix::unpack(const uint8_t* in, size_t len) {
    if (!in || len != packedBytes()) return false;
    for (int i = 0; i < cells(); ++i) {
        const uint8_t v = static_cast<uint8_t>((in[i / 4] >> ((i % 4) * 2)) & 0x3);
        // 3 is the only value two bits can hold that no mark uses. It reads
        // as unmarked.
        _mark[i] = (v <= static_cast<uint8_t>(Mark::Empty))
                       ? v
                       : static_cast<uint8_t>(Mark::Unknown);
    }
    return true;
}

}  // namespace sd
