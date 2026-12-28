#pragma once
// -----------------------------------------------------------------------------
//  AimCursor: a grid selection steered by turning the device while a button
//  is held. Hardware-free and unit-tested on the host.
//
//  The cursor reads the gyro, not gravity. An accelerometer is blind to
//  rotation about the down axis, so the steering wrist would change with how
//  the device is held, and a steep resting attitude would scale one axis. The
//  gyro reads the device's own axes: the same wrist in every posture, nothing
//  to re-level.
//
//  The integrated angle maps onto a cell, so the cursor is a position, not a
//  velocity. It stops when the wrist stops, and the lag is one late sample.
//
//  Turning back to a comfortable angle is also a turn, so a clutch says which
//  turns count. The cursor follows the wrist only while A is held, the way
//  lifting a mouse works, which unbounds the range. A press is answered from
//  the cell held when the finger landed, out of a short history. A hold
//  releases onto the cell from just before the finger came off.
//
//  A gyro at rest reads a bias, measured while the device is still and the
//  button is up. Below a small rate a reading counts as a hand, not a turn.
//  Drift accumulates only while the button is held.
//
//  Axes measured on the panel: landscape (rotation 1), +Z out of the screen,
//  screen-right = -Y and screen-up = +X. The cursor takes the low side:
//
//      cursor x (right) <- +gyro.x        cursor y (down) <- -gyro.y
//
// -----------------------------------------------------------------------------
#include "mathx/Vec3.h"

#include <cstdint>

namespace sd {

struct AimCursorConfig {
    int cols = 16;
    int rows = 9;

    /// Degrees of turn per cell, the same on both axes: different scales would
    /// bend a diagonal sweep.
    float degPerCell = 2.5f;

    /// How far past the halfway line, in cell widths, before the selection
    /// gives. 0 dithers; 0.5 needs a whole extra cell of travel.
    float hysteresis = 0.15f;

    /// Below this, per axis and after the bias comes off, a rate is a hand and
    /// is not integrated. Tremor averages to nothing; a leftover bias does not.
    float deadbandDps = 1.0f;
};

class AimCursor {
public:
    /// A device in a hand is never still, so this gate is generous: it must
    /// admit an uncalibrated part, whose zero can sit degrees a second off.
    static constexpr float kStillDps = 3.0f;

    /// Still samples before the bias estimate counts as known, about a second
    /// at the sensor's rate. Nothing waits for it; the deadband covers the gap.
    static constexpr int kBiasNeeded = 100;

    /// A dome switch closes after the case is already loaded, so the shake
    /// starts before the press is reported. Kept small: heldMs carries most of
    /// the interval, and over-reaching answers with the cell before the
    /// intended one.
    static constexpr uint32_t kPressLeadMs = 20;

    /// How far back a hold's release looks for the cell to freeze on. The thumb
    /// easing off torques the case for the last tens of milliseconds, so the
    /// cell it lands on is not the one the player saw. Longer than the press
    /// lead, since letting go is slower than landing.
    static constexpr uint32_t kReleaseLeadMs = 60;

    void configure(const AimCursorConfig& c);

    /// Centres the cursor, lets go of the clutch and forgets the history. The
    /// bias estimate is kept: it belongs to the sensor, not the board.
    void reset(uint32_t nowMs);

    /// The clutch. Between grab() and release() the cursor follows the wrist;
    /// outside them it is frozen and turn() only listens for the bias.
    void grab(uint32_t nowMs);

    /// Lets go and freezes the cursor on the cell it was on `leadMs` ago.
    /// Lifting a finger moves the device as landing one does.
    void release(uint32_t nowMs, uint32_t leadMs);

    bool held() const { return _held; }

    /// Feeds one gyro sample, in degrees per second in the body frame, with
    /// the interval since the previous one. Returns true when the selected
    /// cell changed. Ignored while the clutch is up, except to learn the bias.
    bool turn(const Vec3& gyroDps, float dt, uint32_t nowMs);

    /// One IMU sample with the clutch worked from button A: down grabs when
    /// `mayGrab`, up lets go. `sampleUs` is the sample's own clock, and the
    /// first sample counts as 10 ms. Returns what turn() returns.
    bool sample(const Vec3& gyroDps, uint32_t sampleUs, bool aDown, bool mayGrab,
                uint32_t nowMs);

    /// Which cell was selected at `atMs`. A press acts on this cell, not on
    /// col()/row(): Click arrives only on lift, and the event carries the
    /// interval to look back across. Falls back to the oldest cell held when
    /// `atMs` predates the history. The trail records only changes, so running
    /// off its end means the cursor was moving fast and nobody was aiming.
    void cellAt(uint32_t atMs, int& col, int& row) const;

    /// cellAt() for a press held `heldMs` and reported at `nowMs`, looking back
    /// a further kPressLeadMs.
    void cellAtPress(uint32_t heldMs, uint32_t nowMs, int& col, int& row) const;

    /// Puts the cursor on a cell, for an app that has just answered a press out
    /// of the history. The display has to agree with the action.
    void select(int col, int row, uint32_t nowMs);

    int col() const { return _col; }
    int row() const { return _row; }

    /// Where the turn sits inside the selected cell, -0.5 to +0.5, clamped.
    float leanX() const { return _leanX; }
    float leanY() const { return _leanY; }

    // -- diagnostics ---------------------------------------------------------
    //  For the debug build's serial log, which measures the constants above:
    //  how far a hold turned, how fast, and how far a press moved the cursor.
    float sweptXDeg() const { return _sweptX; }  ///< since grab(), signed
    float sweptYDeg() const { return _sweptY; }
    float peakDps() const { return _peakDps; }   ///< since grab(), either axis
    const Vec3& bias() const { return _bias; }
    bool  biasKnown() const { return _biasN >= kBiasNeeded; }

private:
    void  forgetTrail();
    void  mark(uint32_t nowMs);
    void  learnBias(const Vec3& gyroDps);
    float quiet(float dps) const;

    AimCursorConfig _c{};

    /// Continuous position in cells, cell 0's centre at 0. Clamped just past
    /// the grid, so the lean saturates at an edge but reversing costs the same
    /// turn as anywhere else.
    float _px = 0.0f, _py = 0.0f;
    float _leanX = 0.0f, _leanY = 0.0f;
    int   _col = 0, _row = 0;
    bool  _held = false;
    uint32_t _lastUs = 0;  ///< the previous sample's clock, 0 before the first

    Vec3 _bias{};
    int  _biasN = 0;

    float _sweptX = 0.0f, _sweptY = 0.0f, _peakDps = 0.0f;

    /// Where the cursor has been, as a ring of changes rather than samples: a
    /// still cell needs no entries, and eight outlasts any press. Seeded on
    /// reset, so there is always something to answer with.
    struct Mark {
        uint32_t at  = 0;
        int16_t  col = 0;
        int16_t  row = 0;
    };
    static constexpr int kTrail = 8;
    Mark    _trail[kTrail]{};
    uint8_t _marks = 0;  ///< how many are valid, capped at kTrail
    uint8_t _next  = 0;  ///< ring write position
};

}  // namespace sd
