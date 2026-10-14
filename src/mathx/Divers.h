#pragma once
// -----------------------------------------------------------------------------
//  Divers holds the game rules and no hardware code. It is a formation shooter
//  in the style of Galaxian (1979), the source of the three rules below.
//
//  This class decides where the formation sits, when an alien breaks out of
//  it, how a dive curves, what a kill is worth and when a wave ends. The app
//  turns gravity into a ship position, calls update() and draws the state.
//  Put every rule here, so `pio test -e native -f test_divers` checks it.
//
//  Coordinates are the panel's at rotation 0: 135 across, 240 down, y growing
//  downwards. The x and y of an alien or a ship are its CENTRE. A heading is in
//  degrees with 0 towards +x and 90 straight down, so a positive turn is
//  clockwise on screen.
//
//  Keep these three rules when tuning:
//
//    * Only diving aliens shoot.
//    * A dive is STEERED. The diver turns towards the ship at a limited rate
//      and weaves. One path generator covers every dive, shaped by
//      kTurnRateDps, kWeaveAmpDeg and kWeaveHz.
//    * One volley is in the air at a time. With automatic fire this rule sets
//      the difficulty, so keep the reload short and put the wave ramp on the
//      aliens. A width power-up adds pellets to the volley, never a second
//      volley.
// -----------------------------------------------------------------------------
#include "mathx/Vec3.h"

#include <cstdint>

namespace sd {

class Divers {
public:
    // -- the field, shared with whatever draws it ----------------------------
    static constexpr int kFieldW = 135;
    static constexpr int kFieldH = 240;
    /// Height in px of the strip that holds score, wave and lives. The game
    /// draws this strip itself and hides the framework chrome during play.
    static constexpr int kHudH = 10;

    // -- the formation -------------------------------------------------------
    static constexpr int kCols = 10;
    static constexpr int kRows = 6;
    /// Size of the array every shape is built into. The fullest shape, WEDGE,
    /// holds 36, so a new shape may hold up to 40.
    static constexpr int kMaxAliens = 40;

    /// One formation layout, drawn as a picture of its rows. F is a flagship,
    /// R red, P purple, B blue and '.' an empty slot.
    struct Shape {
        const char* name;
        const char* row[kRows];
    };

    static constexpr int kShapeCount = 6;
    static constexpr Shape kShapes[kShapeCount] = {
        {"WEDGE", {"....FF....",
                   "..RRRRRR..",
                   ".PPPPPPPP.",
                   "BBBBBBBBBB",
                   "BBBBBBBBBB",
                   ".........."}},
        {"BOW",   {"...FFFF...",
                   "..RRRRRR..",
                   ".PPPPPPPP.",
                   "PP......PP",
                   "BB......BB",
                   "BB......BB"}},
        {"TWIN",  {"FF......FF",
                   "RRR....RRR",
                   "PPPP..PPPP",
                   "BBBB..BBBB",
                   "BBBB..BBBB",
                   ".........."}},
        {"VEE",   {"BBBBBBBBBB",
                   ".PPPPPPPP.",
                   "..PPPPPP..",
                   "...RRRR...",
                   "....FF....",
                   ".........."}},
        {"PINCER",{"PPP....PPP",
                   "BBB....BBB",
                   "BBB....BBB",
                   "RRR....RRR",
                   "...FFFF...",
                   ".........."}},
        {"DIAMOND",{"....FF....",
                    "...RRRR...",
                    "..PPPPPP..",
                    ".BBBBBBBB.",
                    "..BBBBBB..",
                    "...BBBB..."}},
    };

    /// The shape a wave is flown in. The shapes repeat every six waves while
    /// the difficulty ramp keeps climbing.
    static const Shape& shapeFor(int wave);

    /// How many aliens a shape holds. The static_asserts at the end of this
    /// file and a test use it to check that the array fits the fullest shape.
    static constexpr int shapeSize(const Shape& s) {
        int n = 0;
        for (int r = 0; r < kRows; ++r)
            for (int c = 0; c < kCols; ++c)
                if (s.row[r][c] != '.') ++n;
        return n;
    }

    static constexpr float kColPitch = 12.0f;
    static constexpr float kRowPitch = 13.0f;
    /// Ten columns of 12 px leave 15 px over, so the block is inset 7.5 px
    /// each side.
    static constexpr float kFormLeft = 7.5f;
    /// Centre y of the top row. It clears the HUD by half an alien plus a
    /// margin.
    static constexpr float kFormTop = 30.0f;
    /// How far the whole block slides each way, in px. Only the sway RATE
    /// rises with the wave. A wider sway takes the outer columns off the panel.
    static constexpr float kSwayPx = 6.0f;

    static constexpr float kAlienHalfW = 4.0f;
    static constexpr float kAlienHalfH = 3.5f;

    // -- the ship ------------------------------------------------------------
    static constexpr float kShipY      = 228.0f;
    /// Half of the 8 x 8 sprite the app draws for it.
    static constexpr float kShipHalfW  = 4.0f;
    static constexpr float kShipHalfH  = 4.0f;
    /// Keeps the whole sprite on the panel at either end of the travel.
    static constexpr float kShipMargin = 6.0f;

    // -- shooting ------------------------------------------------------------
    static constexpr int   kMaxAlienShots = 8;
    static constexpr float kShotHalfW     = 1.0f;
    static constexpr float kShotHalfH     = 3.0f;

    /// Pellets in the widest volley. It also sizes the player's shot array.
    static constexpr int kMaxPlayerShots = 3;

    /// Highest tier of each power-up.
    ///
    /// Whatever the width, ONE VOLLEY is in the air at a time. The next volley
    /// waits until every pellet of the last one leaves the panel or hits
    /// something. Width tiers add coverage and rate tiers add fire rate.
    static constexpr int kMaxTier = 3;

    /// Tier 1 is the starting gun. Tier 3 is the fastest gun that still needs
    /// aiming; a faster one fires a continuous stream.
    static constexpr float kRateCooldownSec[kMaxTier] = {0.10f, 0.05f, 0.02f};
    static constexpr float kRateShotSpeed[kMaxTier]   = {260.0f, 310.0f, 360.0f};
    /// Half the gap between the outer pellets of a volley, per tier.
    static constexpr float kWidthSpreadPx[kMaxTier]   = {0.0f, 3.0f, 6.0f};

    // -- power-ups -------------------------------------------------------------
    static constexpr int   kMaxCapsules    = 3;
    /// Fall speed in px/s. It is slower than any alien bullet, so the player
    /// can chase a capsule down.
    static constexpr float kCapsuleSpeed   = 45.0f;
    static constexpr float kCapsuleHalfW   = 3.5f;
    static constexpr float kCapsuleHalfH   = 3.5f;
    /// How long a caught power-up lasts, in seconds. Each catch restarts the
    /// clock. When it runs out, that kind drops straight back to tier 1.
    ///
    /// The clock runs only in Phase::Playing.
    static constexpr float kPowerSec = 20.0f;
    /// Chance that a kill drops a capsule, by alien kind, in the order of
    /// AlienKind below. A flagship drops one most often.
    ///
    /// Over 24 simulated games these values leave the ship upgraded 47 % of
    /// the time, with both kinds at once 9 % and a top tier 15 %. They do not
    /// change the wave a run reaches.
    static constexpr float kDropChance[4] = {0.04f, 0.05f, 0.06f, 0.15f};

    // -- a dive --------------------------------------------------------------
    /// Maximum turn rate of a diver, in deg/s. It sets the size of the loop out
    /// of the formation; a lower rate makes a wider arc.
    static constexpr float kTurnRateDps = 200.0f;
    /// The weave added to the steered heading, as amplitude in degrees and
    /// frequency in Hz.
    static constexpr float kWeaveAmpDeg = 22.0f;
    static constexpr float kWeaveHz     = 1.1f;
    /// A diver steers towards this y, below the ship, at the ship's current x.
    static constexpr float kDiveAimY = kShipY + 24.0f;
    /// Below this y a diver stops steering and holds its heading. A diver that
    /// steers all the way down cannot be dodged.
    static constexpr float kCommitY = 150.0f;
    /// How far below the panel a diver must get before it comes round again.
    static constexpr float kExitY = kFieldH + 12.0f;
    /// Where it re-enters, and how close to its slot counts as back in.
    static constexpr float kEntryY   = -10.0f;
    static constexpr float kRejoinPx = 2.5f;

    /// A flagship takes two escorts, one either side. These are their offsets
    /// in the flagship's frame, in px.
    static constexpr float kEscortOffX = 11.0f;
    static constexpr float kEscortOffY = 7.0f;
    /// One dive in four is the flagship's, when one is there to send.
    static constexpr int kFlagshipEveryNthDive = 4;

    // -- the round -----------------------------------------------------------
    static constexpr int   kLives        = 3;
    static constexpr float kReadySec     = 1.5f;
    static constexpr float kDyingSec     = 1.2f;
    static constexpr float kWaveClearSec = 1.0f;

    /// Longest step update() takes, in seconds. A longer frame is clamped to
    /// this, so nothing can move through the ship between two steps.
    static constexpr float kMaxStepSec = 0.05f;

    // -- tilt ----------------------------------------------------------------
    /// How far the ship travels either side of centre.
    static constexpr float kTravelPx = kFieldW * 0.5f - kShipMargin;

    /// The wrist angle, in degrees, that reaches the end of that travel.
    static constexpr float kFullTiltDeg = 12.0f;

    /// Dead zone in degrees about the captured zero, so a still hand gives a
    /// still ship. shipXForTilt() subtracts it from the angle, so the ship
    /// eases out of the dead zone without a jump.
    static constexpr float kDeadbandDeg = 0.6f;

    /// How much of the response is a straight line; the rest is cubic. This
    /// is the expo curve of an RC transmitter, with fine control at the centre.
    ///
    /// At 0.4 the centre moves about 2.2 px per degree, against 5.4 for a
    /// straight line to the same 12 degrees. The last few degrees make up the
    /// difference. 1.0 is a straight line; 0.0 is pure cubic and too vague to
    /// aim with.
    static constexpr float kExpoLinear = 0.4f;

    // -- explosions ------------------------------------------------------------
    static constexpr int   kMaxBlasts = 6;
    static constexpr float kBlastSec  = 0.35f;

    // -- layout checks -------------------------------------------------------
    static_assert(kFormLeft + kCols * kColPitch <= kFieldW,
                  "the formation is wider than the panel");
    static_assert(kFormLeft - kSwayPx >= 0.0f,
                  "the sway takes the outer column off the panel");
    static_assert(kFormTop - kAlienHalfH > kHudH,
                  "the top row is under the HUD");
    static_assert(kFormTop + (kRows - 1) * kRowPitch + kAlienHalfH < kShipY,
                  "the bottom row is on top of the ship");
    static_assert(kShipMargin >= kShipHalfW,
                  "the ship hangs off the edge of the panel");
    static_assert(kCommitY > kFormTop + (kRows - 1) * kRowPitch,
                  "a diver commits before it has left the formation");
    static_assert(kDiveAimY >= kExitY,
                  "a diver would turn back up before it leaves the panel");

    // -------------------------------------------------------------------------
    enum class Phase : uint8_t {
        Ready,      ///< formation is up, the ship is not yet shot at
        Playing,
        Dying,      ///< the ship has been hit; divers are cleared
        WaveClear,
        GameOver,
    };

    enum class AlienKind : uint8_t { Blue, Purple, Red, Flagship };

    enum class AlienState : uint8_t {
        Dead,
        Formation,
        Diving,
        Returning,  ///< off the bottom, coming back in at the top
    };

    struct Alien {
        float      x = 0.0f, y = 0.0f;
        float      headingDeg = 90.0f;
        float      weavePhase = 0.0f;
        AlienKind  kind   = AlienKind::Blue;
        AlienState state  = AlienState::Dead;
        uint8_t    row = 0, col = 0;
        /// Index of the flagship this one is escorting, or -1. An escort holds
        /// station in the leader's frame. When the leader dies, its escorts are
        /// cut loose and the group scatters.
        int8_t     leader = -1;
        float      offX   = 0.0f;
    };

    struct Shot {
        float x = 0.0f, y = 0.0f;
        float vy = 0.0f;
        bool  alive = false;
    };

    struct Blast {
        float x = 0.0f, y = 0.0f;
        float age = 0.0f;
        bool  alive = false;
    };

    enum class PowerKind : uint8_t { Width, Rate };

    struct Capsule {
        float     x = 0.0f, y = 0.0f;
        PowerKind kind = PowerKind::Width;
        bool      alive = false;
    };

    /// Every value that changes with the wave. Each is linear in the wave and
    /// capped, so the difficulty stops rising at the caps.
    struct WaveSpec {
        float diveSpeed;         ///< px/s
        int   maxDivers;         ///< flying at once, escorts included
        float diveGapSec;        ///< between launches
        float diverFirePerSec;   ///< per diver
        float alienShotSpeed;    ///< px/s
        float swayHz;
    };

    static WaveSpec waveSpec(int wave);

    /// What an alien is worth. A diving flagship scores more for each of its
    /// escorts still flying when it dies.
    static int scoreFor(AlienKind kind, bool diving, int escortsAlive);

    /// The lateral inclination of the device, in degrees, positive when the
    /// right-hand edge drops.
    ///
    /// At rotation 0 the StickS3 reads (0, 0, +1) on its back and the wrist
    /// turns about Y. The angle comes from the normalised X component alone,
    /// negated because body +X points screen LEFT at this rotation.
    ///
    /// Using only that component makes the reading independent of how far the
    /// panel is pitched towards the player. The game plays the same flat on a
    /// desk and held up.
    static float lateralDeg(const Vec3& accel);

    // -- fusing the two sensors ----------------------------------------------
    //  The tilt angle comes from a complementary filter. It integrates the gyro
    //  rate for the short term, and the accelerometer angle pulls the result
    //  back slowly to cancel gyro drift. The accelerometer alone reads a quick
    //  sideways wrist movement partly as TILT, briefly in the wrong direction.

    /// Time constant, in seconds, of the accelerometer's pull. At 0.5 s a gyro
    /// zero error of 1 deg/s settles at a 0.5 deg offset, inside kDeadbandDeg.
    static constexpr float kFuseTauSec = 0.5f;

    /// Which way a positive gyro reading turns the angle.
    ///
    /// This sign is derived on paper and was never measured on the device.
    /// lateralDeg() is -asin(a.x), and a body turned by +t about +Y sees
    /// gravity move to a.x = -sin t. So the angle is +t and its rate is
    /// +gyro.y. This holds for any right-handed body frame, and the two sensors
    /// share one.
    ///
    /// If a quick flick kicks back before it moves, the sign is wrong. Set it
    /// to -1.
    static constexpr float kGyroSign = 1.0f;

    /// One step of the filter. `gyroDps` is the rate about body Y.
    ///
    /// A `dt` of zero or less, or over 0.5 s, is a gap: the sensor was off, or
    /// another app held it. The step then returns `accelDeg` unchanged.
    static float fuseTilt(float prevDeg, float accelDeg, float gyroDps, float dt);

    /// Where the ship sits for a wrist angle, given the zero last captured.
    static float shipXForTilt(float rollDeg, float zeroDeg);

    // -------------------------------------------------------------------------
    /// Starts a new game at wave 1. The seed picks the order of the dives.
    void reset(uint32_t seed);

    /// Advances by `dt` seconds with the ship centred on `shipX`. To pause,
    /// stop calling it.
    void update(float dt, float shipX);

    Phase phase() const { return _phase; }
    bool  over() const { return _phase == Phase::GameOver; }
    int   score() const { return _score; }
    int   wave() const { return _wave; }
    int   lives() const { return _lives; }
    /// Aliens still on the board, in formation or in the air.
    int   alive() const;
    int   diving() const;
    float shipX() const { return _shipX; }

    const Alien&   alien(int i) const { return _alien[i]; }
    const Shot&    playerShot(int i) const { return _shot[i]; }
    const Shot&    alienShot(int i) const { return _alienShot[i]; }
    const Blast&   blast(int i) const { return _blast[i]; }
    const Capsule& capsule(int i) const { return _capsule[i]; }

    /// True while any pellet of the last volley is still in the air.
    bool volleyAlive() const;

    /// The shape this wave is flown in, for a screen that announces it.
    const Shape& shape() const { return shapeFor(_wave); }

    int widthTier() const { return _widthTier; }
    int rateTier() const { return _rateTier; }
    /// How much of each power-up's clock is left, 0..1, for the bars.
    float widthLeft01() const { return _widthSec / kPowerSec; }
    float rateLeft01() const { return _rateSec / kPowerSec; }

private:
    void  buildFormation();
    void  stepPlay(float dt);
    void  stepFormation(float dt);
    void  stepDivers(float dt, const WaveSpec& spec);
    void  stepShots(float dt);
    void  stepBlasts(float dt);
    void  launchDive(const WaveSpec& spec);
    void  fire();
    void  stepPower(float dt);
    void  stepCapsules(float dt);
    void  dropCapsule(const Alien& a);
    void  take(PowerKind k);
    float cooldownSec() const { return kRateCooldownSec[_rateTier - 1]; }
    float shotSpeed() const { return kRateShotSpeed[_rateTier - 1]; }
    void  hit(int index);
    void  loseLife();
    void  clearDivers();
    void  addBlast(float x, float y);
    void  collide();

    /// Where alien `a`'s slot is now, sway included.
    float slotX(const Alien& a) const;
    float slotY(const Alien& a) const;

    float rand01();

    Alien   _alien[kMaxAliens];
    Shot    _shot[kMaxPlayerShots];     ///< one volley, one to three pellets
    Shot    _alienShot[kMaxAlienShots];
    Blast   _blast[kMaxBlasts];
    Capsule _capsule[kMaxCapsules];

    Phase _phase = Phase::Ready;
    int   _score = 0;
    int   _wave  = 1;
    int   _lives = kLives;

    float _shipX     = kFieldW * 0.5f;
    float _cooldown  = 0.0f;
    float _swayPhase = 0.0f;
    float _diveTimer = 0.0f;
    float _phaseTimer = 0.0f;
    int   _dives     = 0;   ///< launched this wave, for the flagship's turn

    int   _widthTier = 1;
    int   _rateTier  = 1;
    float _widthSec  = 0.0f;   ///< left on the clock; 0 means tier 1
    float _rateSec   = 0.0f;

    uint32_t _rng = 1u;
};

// -- shape checks; they need the complete class -------------------------------
static_assert(Divers::shapeSize(Divers::kShapes[0]) <= Divers::kMaxAliens &&
                  Divers::shapeSize(Divers::kShapes[1]) <= Divers::kMaxAliens &&
                  Divers::shapeSize(Divers::kShapes[2]) <= Divers::kMaxAliens &&
                  Divers::shapeSize(Divers::kShapes[3]) <= Divers::kMaxAliens &&
                  Divers::shapeSize(Divers::kShapes[4]) <= Divers::kMaxAliens &&
                  Divers::shapeSize(Divers::kShapes[5]) <= Divers::kMaxAliens,
              "a shape holds more aliens than the array does");
static_assert(Divers::shapeSize(Divers::kShapes[0]) > 0 &&
                  Divers::shapeSize(Divers::kShapes[3]) > 0 &&
                  Divers::shapeSize(Divers::kShapes[5]) > 0,
              "a shape with nothing in it is a wave that clears itself");

}  // namespace sd
