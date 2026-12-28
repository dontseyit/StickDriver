#include "mathx/AimCursor.h"

#include "mathx/Rotation.h"

#include <cmath>

namespace sd {

namespace {

/// Which cell a continuous position selects, given the one already held.
///
/// The selection jumps to the cell `pos` is in, however far that is.
/// Hysteresis stops dithering at a boundary. It does not slow a fast sweep to
/// one cell per sample.
int settle(float pos, int cell, int count, float hyst) {
    const float here = static_cast<float>(cell);
    if (pos > here + 0.5f + hyst || pos < here - 0.5f - hyst)
        cell = static_cast<int>(std::floor(pos + 0.5f));
    if (cell < 0) cell = 0;
    if (cell >= count) cell = count - 1;
    return cell;
}

/// Just past the outermost cell centres by the width of the band, so the lean
/// can reach the edge and a reversal responds at once.
float clampPos(float pos, int count, float hyst) {
    const float lo = -0.5f - hyst;
    const float hi = static_cast<float>(count - 1) + 0.5f + hyst;
    return pos < lo ? lo : (pos > hi ? hi : pos);
}

float clampLean(float v) { return v < -0.5f ? -0.5f : (v > 0.5f ? 0.5f : v); }

int clampCell(int v, int count) { return v < 0 ? 0 : (v >= count ? count - 1 : v); }

}  // namespace

// -----------------------------------------------------------------------------
void AimCursor::configure(const AimCursorConfig& c) {
    _c = c;
    if (_c.cols < 1) _c.cols = 1;
    if (_c.rows < 1) _c.rows = 1;
    if (_c.hysteresis < 0.0f) _c.hysteresis = 0.0f;
    if (_c.degPerCell <= 0.0f) _c.degPerCell = 1.0f;
    if (_c.deadbandDps < 0.0f) _c.deadbandDps = 0.0f;
    _bias  = Vec3{};
    _biasN = 0;
    reset(0);
}

void AimCursor::reset(uint32_t nowMs) {
    _col   = _c.cols / 2;
    _row   = _c.rows / 2;
    _px    = static_cast<float>(_col);
    _py    = static_cast<float>(_row);
    _leanX = 0.0f;
    _leanY = 0.0f;
    _held  = false;
    forgetTrail();
    mark(nowMs);
}

// -----------------------------------------------------------------------------
//  The clutch
// -----------------------------------------------------------------------------
void AimCursor::grab(uint32_t nowMs) {
    (void)nowMs;
    _held    = true;
    _sweptX  = 0.0f;
    _sweptY  = 0.0f;
    _peakDps = 0.0f;
}

void AimCursor::release(uint32_t nowMs, uint32_t leadMs) {
    if (!_held) return;
    _held = false;
    int col = _col, row = _row;
    cellAt(nowMs - leadMs, col, row);
    select(col, row, nowMs);
}

bool AimCursor::sample(const Vec3& gyroDps, uint32_t sampleUs, bool aDown, bool mayGrab,
                       uint32_t nowMs) {
    // An unsigned difference survives micros() wrapping every 71 minutes.
    const float dt = (_lastUs != 0) ? static_cast<float>(sampleUs - _lastUs) * 1e-6f : 0.01f;
    _lastUs = sampleUs;

    // The clutch engages on the press, not the LongPress half a second later.
    // A tap engages it too, so a press is answered from the history and not
    // from where the cursor is on Click. Letting go here also catches a
    // release the queue never delivered because A+B formed a chord.
    if (aDown && !_held && mayGrab) {
        grab(nowMs);
    } else if (!aDown && _held) {
        release(nowMs, kReleaseLeadMs);
    }
    return turn(gyroDps, dt, nowMs);
}

void AimCursor::cellAtPress(uint32_t heldMs, uint32_t nowMs, int& col, int& row) const {
    cellAt(nowMs - heldMs - kPressLeadMs, col, row);
}

// -----------------------------------------------------------------------------
//  Bias
// -----------------------------------------------------------------------------
void AimCursor::learnBias(const Vec3& gyroDps) {
    // A running mean, because a MEMS gyro's zero moves with temperature and
    // this board warms forty degrees after a cold start. The mean is slow, so
    // the tail of a movement the stillness gate let through cannot pull it
    // far. It is fed only while the clutch is up.
    constexpr float kAlpha = 0.02f;
    if (_biasN == 0) _bias = gyroDps;
    else             _bias += (gyroDps - _bias) * kAlpha;
    if (_biasN < kBiasNeeded) ++_biasN;
}

float AimCursor::quiet(float dps) const {
    return (std::fabs(dps) < _c.deadbandDps) ? 0.0f : dps;
}

// -----------------------------------------------------------------------------
bool AimCursor::turn(const Vec3& gyroDps, float dt, uint32_t nowMs) {
    if (!(dt > 0.0f) || dt > 0.25f) return false;  // a gap this long is a dropped stream

    if (!_held) {
        if (isStationary(gyroDps, kStillDps)) learnBias(gyroDps);
        return false;
    }

    // The header gives the axes and the signs. A positive rotation about +X
    // tips the right-hand edge down, and the cursor takes the low side.
    const float rx = quiet(gyroDps.x - _bias.x);
    const float ry = -quiet(gyroDps.y - _bias.y);

    const float peak = std::fmax(std::fabs(rx), std::fabs(ry));
    if (peak > _peakDps) _peakDps = peak;
    _sweptX += rx * dt;
    _sweptY += ry * dt;

    _px = clampPos(_px + rx * dt / _c.degPerCell, _c.cols, _c.hysteresis);
    _py = clampPos(_py + ry * dt / _c.degPerCell, _c.rows, _c.hysteresis);

    const int wasCol = _col;
    const int wasRow = _row;

    _col = settle(_px, _col, _c.cols, _c.hysteresis);
    _row = settle(_py, _row, _c.rows, _c.hysteresis);

    _leanX = clampLean(_px - static_cast<float>(_col));
    _leanY = clampLean(_py - static_cast<float>(_row));

    const bool moved = (_col != wasCol || _row != wasRow);
    if (moved) mark(nowMs);
    return moved;
}

// -----------------------------------------------------------------------------
//  The trail
// -----------------------------------------------------------------------------
void AimCursor::forgetTrail() {
    _marks = 0;
    _next  = 0;
}

void AimCursor::mark(uint32_t nowMs) {
    _trail[_next] = Mark{nowMs, static_cast<int16_t>(_col), static_cast<int16_t>(_row)};
    _next         = static_cast<uint8_t>((_next + 1) % kTrail);
    if (_marks < kTrail) ++_marks;
}

void AimCursor::cellAt(uint32_t atMs, int& col, int& row) const {
    col = _col;
    row = _row;
    if (_marks == 0) return;

    // Newest first. The last mark laid at or before `atMs` is the cell selected
    // then, because a mark is only written when the cell changes.
    for (int i = 0; i < _marks; ++i) {
        const int k = (_next + kTrail - 1 - i) % kTrail;
        if (static_cast<int32_t>(atMs - _trail[k].at) >= 0) {
            col = _trail[k].col;
            row = _trail[k].row;
            return;
        }
    }

    const int oldest = (_next + kTrail - _marks) % kTrail;
    col = _trail[oldest].col;
    row = _trail[oldest].row;
}

void AimCursor::select(int col, int row, uint32_t nowMs) {
    _col   = clampCell(col, _c.cols);
    _row   = clampCell(row, _c.rows);
    _px    = static_cast<float>(_col);
    _py    = static_cast<float>(_row);
    _leanX = 0.0f;
    _leanY = 0.0f;
    mark(nowMs);
}

}  // namespace sd
