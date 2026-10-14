// -----------------------------------------------------------------------------
//  Host-side tests for the inclinometer maths.  `pio test -e native`
//
//  The accuracy claims in LevelApp.h are testable, and an instrument whose
//  maths is only ever validated by eyeballing a screen is one nobody should
//  trust.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <initializer_list>

#include "mathx/Capture.h"
#include "mathx/Filter.h"
#include "mathx/Inclinometer.h"
#include "mathx/ToneMap.h"

using namespace sd;

namespace {

/// The gravity vector a perfect sensor would report for a device tilted by
/// `pitchDeg` about Y and `rollDeg` about X, starting from screen-up.
Vec3 poseFlat(float pitchDeg, float rollDeg) {
    const float p = toRad(pitchDeg), r = toRad(rollDeg);
    // Elevation of +X is p and of +Y is r, by construction.
    Vec3 g{std::sin(p), std::sin(r), 0.0f};
    const float rem = 1.0f - g.x * g.x - g.y * g.y;
    g.z             = std::sqrt(rem > 0.0f ? rem : 0.0f);
    return g;
}

/// A sensor with a bias and a scale error, as the real part has.
Vec3 imperfect(const Vec3& truth, const Vec3& bias, const Vec3& gain) {
    return truth.scaled(gain) + bias;
}

}  // namespace

// -----------------------------------------------------------------------------
void test_axis_elevation_is_exact() {
    // The elevation of an axis is exactly asin of that component at any
    // attitude, not merely for small angles.
    for (float deg = -80.0f; deg <= 80.0f; deg += 7.0f) {
        const Vec3 g = poseFlat(deg, 0.0f);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, deg, axisElevationDeg(g, 0));
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.0f, axisElevationDeg(g, 1));
    }
}

void test_axes_are_independent() {
    // Tilting one axis must not move the other's reading: the property that
    // makes a two-axis bubble honest.
    const Vec3 g = poseFlat(12.0f, -30.0f);
    TEST_ASSERT_FLOAT_WITHIN(2e-3f, 12.0f, axisElevationDeg(g, 0));
    TEST_ASSERT_FLOAT_WITHIN(2e-3f, -30.0f, axisElevationDeg(g, 1));
}

// -----------------------------------------------------------------------------
void test_flip_calibration_recovers_bias_and_gain() {
    const Vec3 bias{0.031f, -0.018f, 0.042f};   // ~30 mg, typical of a BMI270
    const Vec3 gain{1.014f, 0.987f, 1.021f};    // ~1.5% scale error

    AxisCal cal;
    for (int axis = 0; axis < 3; ++axis) {
        Vec3 up{}, down{};
        up[axis]   = 1.0f;
        down[axis] = -1.0f;
        cal.applyFlipPair(axis, imperfect(up, bias, gain),
                          imperfect(down, bias, gain));
    }

    TEST_ASSERT_TRUE(cal.complete());
    for (int i = 0; i < 3; ++i) {
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, bias[i], cal.bias[i]);
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, gain[i], cal.gain[i]);
    }

    // And the calibration must actually fix an arbitrary attitude.
    const Vec3 truth = poseFlat(6.5f, -3.25f);
    const Vec3 fixed = cal.apply(imperfect(truth, bias, gain)).normalized();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 6.5f, axisElevationDeg(fixed, 0));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -3.25f, axisElevationDeg(fixed, 1));
}

void test_flip_calibration_rejects_bad_poses() {
    // Two captures that were not 180 deg apart give a nonsense gain; the axis
    // must be left untouched rather than poisoned.
    AxisCal cal;
    cal.applyFlipPair(2, {0, 0, 1.0f}, {0, 0, 0.6f});
    TEST_ASSERT_FALSE(cal.axisValid(2));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, cal.gain.z);
}

// -----------------------------------------------------------------------------
void test_reversal_separates_instrument_error_from_surface() {
    // A 0.8 deg instrument error on a surface that itself slopes 0.5 deg. The
    // point of the method is telling the two apart without a surface known to
    // be level.
    const float instX = 0.80f, instY = -0.35f;
    const float surfX = 0.50f, surfY = 0.20f;

    ReversalCalibration rev;
    rev.begin(Face{2, 1.0f});

    // Pose 1: instrument error and surface slope add.
    // Pose 2: spun 180 deg, so the surface reverses and the error does not.
    const Vec3 p1 = poseFlat(instX + surfX, instY + surfY);
    const Vec3 p2 = poseFlat(instX - surfX, instY - surfY);

    TEST_ASSERT_FALSE(rev.capture(p1));
    TEST_ASSERT_TRUE(rev.capture(p2));

    TEST_ASSERT_FLOAT_WITHIN(0.01f, instX, rev.errorDeg()[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, instY, rev.errorDeg()[1]);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, surfX, rev.surfaceTiltA());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, surfY, rev.surfaceTiltB());
}

void test_reversal_offsets_null_the_reading() {
    const float instX = 0.62f, instY = -0.41f;

    ReversalCalibration rev;
    rev.begin(Face{2, 1.0f});
    rev.capture(poseFlat(instX + 0.3f, instY - 0.15f));
    rev.capture(poseFlat(instX - 0.3f, instY + 0.15f));

    Inclinometer inc;
    inc.setFace(Face{2, 1.0f});
    inc.setZeroOffsets(rev.errorDeg());

    // A truly level surface must now read zero, error and all.
    const LevelReading r = inc.solveUnit(poseFlat(instX, instY));
    TEST_ASSERT_TRUE(r.valid);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, r.tiltA);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, r.tiltB);
}

// -----------------------------------------------------------------------------
void test_zero_button_levels_against_an_arbitrary_surface() {
    Inclinometer inc;
    inc.setFace(Face{2, 1.0f});

    // Nominate a 12 deg ramp as "level"...
    const Vec3 ramp = poseFlat(12.0f, -5.0f);
    inc.setReference(ramp);

    // ...it now reads zero...
    LevelReading r = inc.solveUnit(ramp);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, r.tiltA);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, r.tiltB);

    // ...and a 2 deg departure from the ramp reads as 2 deg, not as 14.
    const Vec3 off = poseFlat(14.0f, -5.0f);
    r              = inc.solveUnit(off);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 2.0f, r.total);

    inc.clearReference();
    r = inc.solveUnit(ramp);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.0f, r.tiltA);
}

void test_face_detection_follows_gravity() {
    Inclinometer inc;
    inc.setAutoFace(true);
    inc.solveUnit({0.0f, 0.0f, 1.0f});
    TEST_ASSERT_EQUAL_INT(2, inc.face().axis);

    inc.solveUnit({0.0f, -1.0f, 0.0f});
    TEST_ASSERT_EQUAL_INT(1, inc.face().axis);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -1.0f, inc.face().sign);

    // Near a corner the face must hold rather than flicker.
    const Face before = inc.face();
    inc.solveUnit(Vec3{0.6f, -0.6f, 0.53f}.normalized());
    TEST_ASSERT_TRUE(before == inc.face());
}

void test_solve_rejects_acceleration() {
    Inclinometer inc;
    TEST_ASSERT_FALSE(inc.solve({0.0f, 0.0f, 0.1f}).valid);   // free fall
    TEST_ASSERT_FALSE(inc.solve({3.0f, 0.0f, 0.0f}).valid);   // a hard shake
    TEST_ASSERT_TRUE(inc.solve({0.0f, 0.0f, 1.0f}).valid);
}

// -----------------------------------------------------------------------------
void test_protractor_measures_the_turn() {
    Protractor p;
    TEST_ASSERT_FALSE(p.measure({0, 0, 1}).valid);

    p.setReference(poseFlat(0.0f, 0.0f));

    for (float turn = 0.0f; turn <= 90.0f; turn += 15.0f) {
        const ProtractorResult r = p.measure(poseFlat(turn, 0.0f));
        TEST_ASSERT_TRUE(r.valid);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, turn, r.included);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, 180.0f - turn, r.supplement);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, (180.0f - turn) * 0.5f, r.miter);
    }
}

void test_protractor_is_axis_agnostic() {
    // The included angle must not depend on which way the device was turned,
    // which is what lets it be held any way up against a workpiece.
    Protractor p;
    const Vec3 ref = Vec3{0.2f, -0.1f, 1.0f}.normalized();
    p.setReference(ref);

    const Vec3 axis = Vec3{1.0f, 2.0f, -0.5f}.normalized();
    const Vec3 spun = rotateAround(ref, axis.cross(ref).normalized(), toRad(37.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 37.0f, p.measure(spun).included);
}

void test_protractor_miter_for_a_square_corner() {
    Protractor p;
    p.setReference(poseFlat(0.0f, 0.0f));
    const ProtractorResult r = p.measure(poseFlat(90.0f, 0.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 90.0f, r.included);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 45.0f, r.miter);  // two 45s close a square
}

// -----------------------------------------------------------------------------
void test_settled_capture_averages_the_noise_away() {
    // 40 samples of +/-0.3 deg dither about a 5 deg truth must average back to
    // the truth far more tightly than any single sample does.
    SettledCapture cap;
    cap.start(40, /*tolerance*/ 1.0f);
    for (int i = 0; i < 40; ++i) {
        const float dither = ((i % 2) ? 0.3f : -0.3f);
        cap.feed(poseFlat(5.0f + dither, 0.0f));
    }
    TEST_ASSERT_EQUAL(SettledCapture::State::Complete, cap.state());
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 5.0f, axisElevationDeg(cap.result(), 0));
}

void test_settled_capture_rejects_a_nudge() {
    SettledCapture cap;
    cap.start(50, /*tolerance*/ 0.35f);
    for (int i = 0; i < 20; ++i) cap.feed(poseFlat(5.0f, 0.0f));
    cap.feed(poseFlat(9.0f, 0.0f));  // knocked
    TEST_ASSERT_EQUAL(SettledCapture::State::Disturbed, cap.state());
    TEST_ASSERT_FALSE(cap.running());
}

void test_stability_detector_separates_still_from_moving() {
    StabilityDetector<32> st;
    st.configure(0.06f);

    for (int i = 0; i < 32; ++i) st.push(poseFlat(3.0f, 0.0f));
    TEST_ASSERT_TRUE(st.stable());

    st.reset();
    for (int i = 0; i < 32; ++i) st.push(poseFlat(3.0f + i * 0.05f, 0.0f));
    TEST_ASSERT_FALSE(st.stable());
}

void test_stability_flag_does_not_chatter_on_the_boundary() {
    // A reading at the threshold must not toggle: a stable reading is quoted
    // from the window mean and an unstable one live, so every toggle is a
    // visible jump in the displayed angle.
    StabilityDetector<32> st;
    st.configure(0.10f, /*release*/ 1.8f);

    for (int i = 0; i < 32; ++i) st.push(poseFlat(2.0f, 0.0f));
    TEST_ASSERT_TRUE(st.stable());

    // Dither just past the acquire threshold but well inside the release one.
    for (int i = 0; i < 64; ++i) {
        st.push(poseFlat(2.0f + ((i % 2) ? 0.06f : -0.06f), 0.0f));
        TEST_ASSERT_TRUE_MESSAGE(st.stable(), "stability dropped inside the band");
    }

    // A genuinely unsteady reading must still clear the flag.
    for (int i = 0; i < 32; ++i) st.push(poseFlat(2.0f + ((i % 2) ? 0.5f : -0.5f), 0.0f));
    TEST_ASSERT_FALSE(st.stable());
}

void test_steady_readout_holds_the_last_digit() {
    // The classic twitchy-level failure: a value hovering on a rounding
    // boundary flipping the displayed digit back and forth every frame.
    SteadyReadout r;
    r.configure(0.1f, 0.65f);

    r.update(0.04f);
    const float first = r.value();
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.0f, first);

    for (int i = 0; i < 50; ++i) {
        r.update(0.04f + ((i % 2) ? 0.012f : -0.012f));
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, first, r.value());
    }

    // But a real move of more than a step must be followed.
    r.update(0.55f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.6f, r.value());
    r.update(-1.24f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, -1.2f, r.value());
}

void test_steady_readout_tracks_a_slow_ramp() {
    // Hysteresis must not turn into a dead band: a genuine slow drift has to
    // come through, one step at a time.
    SteadyReadout r;
    r.configure(0.1f);
    r.update(0.0f);
    for (int i = 0; i <= 100; ++i) r.update(i * 0.02f);
    TEST_ASSERT_FLOAT_WITHIN(0.11f, 2.0f, r.value());
}

/// Sustained zero-mean vibration on top of a static pose: a desk in a building,
/// or a hand. Real acceleration with large instantaneous peaks that average to
/// nothing. Incommensurate frequencies per axis so nothing aliases.
static Vec3 vibrating(float tiltDeg, int i, float ampG) {
    Vec3 s = poseFlat(tiltDeg, 0.0f);
    s.x += std::sin(i * 0.70f) * ampG;
    s.y += std::sin(i * 1.13f + 1.0f) * ampG;
    s.z += std::sin(i * 0.41f + 2.0f) * ampG;
    return s.normalized();
}

void test_filter_rejects_vibration_rather_than_tracking_it() {
    // The defect this guards against: judging "is this movement real?" from the
    // newest sample lets vibration cross the knee, so the filter speeds up and
    // tracks the wobble it was meant to reject. At 20 mg that was 0.145 deg of
    // constant wander, plainly visible on the display.
    const Vec3 truth = poseFlat(1.0f, 0.0f);

    for (float amp : {0.003f, 0.010f, 0.020f}) {
        AdaptiveVec3Filter f;
        f.configure(0.005f, 0.22f, 0.004f);  // the Normal preset

        float worst = 0.0f;
        for (int i = 0; i < 3000; ++i) {
            const Vec3 out = f.update(vibrating(1.0f, i, amp)).normalized();
            if (i > 1500) {
                const float e = toDeg(angleBetween(out, truth));
                if (e > worst) worst = e;
            }
        }
        TEST_ASSERT_TRUE_MESSAGE(worst < 0.03f, "filter is tracking vibration");
    }
}

void test_damping_stays_responsive_to_a_real_move() {
    // Rejecting vibration must not become refusing to move. A genuine 5 deg
    // step, with ordinary vibration present, has to be fully through in a few
    // seconds on every preset.
    struct Preset { float slow, fast; float settleLimitS; };
    const Preset presets[] = {
        {0.015f, 0.30f, 2.0f},
        {0.005f, 0.22f, 3.5f},
        {0.002f, 0.12f, 7.0f},
    };

    for (const auto& p : presets) {
        AdaptiveVec3Filter f;
        f.configure(p.slow, p.fast, 0.004f);
        for (int i = 0; i < 2000; ++i) f.update(vibrating(0.0f, i, 0.008f));

        const Vec3 target = poseFlat(5.0f, 0.0f);
        float      settleS = 99.0f;
        for (int i = 1; i <= 4000; ++i) {
            const Vec3 out = f.update(vibrating(5.0f, i, 0.008f)).normalized();
            if (toDeg(angleBetween(out, target)) < 0.05f) {  // within 1% of the step
                settleS = i / 100.0f;
                break;
            }
        }
        TEST_ASSERT_TRUE_MESSAGE(settleS < p.settleLimitS, "preset is sluggish");
    }
}

void test_damping_presets_settle_below_their_stability_threshold() {
    // The mis-tuning this guards against: if a preset's filtered noise floor is
    // larger than its paired threshold, STABLE never latches, the display keeps
    // flicking between the live sample and the window mean, and the level feels
    // nervous however much smoothing is applied.
    struct Preset { float slow, fast, stabilityDeg; };
    const Preset presets[] = {
        {0.015f, 0.30f, 0.12f},
        {0.005f, 0.22f, 0.07f},
        {0.002f, 0.12f, 0.04f},
    };

    for (const auto& p : presets) {
        AdaptiveVec3Filter f;
        f.configure(p.slow, p.fast, 0.004f);
        StabilityDetector<64> st;
        st.configure(p.stabilityDeg);

        for (int i = 0; i < 3000; ++i) {
            st.push(f.update(vibrating(1.0f, i, 0.020f)).normalized());
        }
        TEST_ASSERT_TRUE_MESSAGE(st.stable(), "preset never reaches STABLE");
    }
}

void test_adaptive_filter_is_still_when_still_and_quick_when_moved() {
    AdaptiveVec3Filter f;
    f.configure(0.005f, 0.22f, 0.004f);  // the Normal preset

    const Vec3 rest = poseFlat(0.0f, 0.0f);
    for (int i = 0; i < 600; ++i) f.update(rest);

    // Noise-sized wobble must barely register.
    const Vec3 before = f.value();
    f.update(rest + Vec3{0.003f, 0.0f, 0.0f});
    TEST_ASSERT_TRUE((f.value() - before).norm() < 0.0001f);

    // A real 20 deg move must still be substantially tracked in well under a
    // second: damping must not become sluggishness.
    const Vec3 moved = poseFlat(20.0f, 0.0f);
    for (int i = 0; i < 40; ++i) f.update(moved);  // 0.4 s at 100 Hz
    TEST_ASSERT_TRUE(toDeg(angleBetween(f.value().normalized(), moved)) < 5.0f);
}

// -----------------------------------------------------------------------------
//  Angle to tone
// -----------------------------------------------------------------------------
namespace {
ToneMap makeToneMap() {
    ToneMapConfig c;
    c.rangeDeg = 5.0f;
    c.toleranceDeg = 0.10f;
    c.fMin = 1000.0f;
    c.fMax = 2600.0f;
    ToneMap m;
    m.configure(c);
    return m;
}
}  // namespace

void test_tone_pitch_rises_monotonically_toward_level() {
    ToneMap m = makeToneMap();
    float prev = 0.0f;
    for (float err = 5.0f; err > 0.1f; err -= 0.05f) {
        const ToneCue cue = m.map(err, false);
        TEST_ASSERT_TRUE_MESSAGE(cue.frequency >= prev, "pitch dipped while improving");
        prev = cue.frequency;
    }
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 1000.0f, m.map(5.0f, false).frequency);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 2600.0f, m.map(0.10f, false).frequency);
    // Beyond full scale it bottoms out rather than going silent or inverting:
    // being a long way off still has to sound like something.
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 1000.0f, m.map(45.0f, false).frequency);
}

void test_tone_gives_every_halving_the_same_audible_step() {
    // The property the whole mapping exists for. A linear map spends its pitch
    // range on the first degree and has nothing left for the last tenth, which
    // is the part you are listening to while nulling.
    ToneMap m = makeToneMap();
    // Only halvings clear of the tolerance boundary: inside it the pitch is
    // deliberately clamped to the top of the range.
    float ratios[6];
    int   n = 0;
    for (float err = 4.0f; err * 0.5f > 0.11f && n < 6; err *= 0.5f) {
        ratios[n++] = m.map(err * 0.5f, false).frequency / m.map(err, false).frequency;
    }
    TEST_ASSERT_TRUE(n >= 4);
    for (int i = 1; i < n; ++i) {
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.01f, ratios[0], ratios[i],
                                         "halving the error is not a constant step");
    }
    // And that step has to be big enough to hear. The band is capped at 2.6 kHz
    // to keep the held tone out of the ear's most sensitive region, which costs
    // pitch range, so the floor here is ~2.4 semitones.
    TEST_ASSERT_TRUE_MESSAGE(ratios[0] > 1.15f, "step too small to hear");
}

void test_tone_does_not_chatter_at_the_tolerance_boundary() {
    // Pulses and the held tone are different playback modes. A reading exactly
    // on the boundary must not flip between them, because each flip tears the
    // audio stream down and rebuilds it, heard as a rattle over the note.
    ToneMap m = makeToneMap();

    // Settle on target, then dither across the acquire threshold.
    m.map(0.02f, false);
    TEST_ASSERT_TRUE(m.onTarget());
    for (int i = 0; i < 200; ++i) {
        const float err = (i % 2) ? 0.09f : 0.13f;  // straddles 0.10
        const ToneCue cue = m.map(err, false);
        TEST_ASSERT_TRUE_MESSAGE(cue.continuous, "dropped off target inside the band");
    }

    // A genuine departure past the release threshold must still let go.
    const ToneCue away = m.map(0.5f, false);
    TEST_ASSERT_FALSE(away.continuous);
    TEST_ASSERT_FALSE(m.onTarget());

    // And it must not re-acquire until it is properly back inside.
    TEST_ASSERT_FALSE(m.map(0.14f, false).continuous);
    TEST_ASSERT_TRUE(m.map(0.08f, false).continuous);
}

void test_tone_beeps_stay_short_enough_to_read_as_pulses() {
    // Also bounds the render buffers in AudioService: a beep may never exceed
    // AudioService::kMaxBeepMs.
    ToneMap m = makeToneMap();
    for (float err = 5.0f; err > 0.11f; err -= 0.05f) {
        const ToneCue cue = m.map(err, false);
        TEST_ASSERT_TRUE_MESSAGE(cue.onMs <= 180, "beep longer than the render cap");
        TEST_ASSERT_TRUE_MESSAGE(cue.onMs < cue.periodMs, "beep fills its whole period");
    }
}

void test_tone_stays_in_the_speakers_usable_band() {
    // The StickS3 driver has almost no output below ~1 kHz, so a tone below
    // that is rattle rather than a quiet note. Nothing the mapping emits, at
    // any error, may fall outside the band.
    ToneMap m = makeToneMap();
    for (float err = 90.0f; err > 0.0f; err -= 0.05f) {
        const ToneCue cue = m.map(err, false);
        TEST_ASSERT_TRUE_MESSAGE(cue.frequency >= 1000.0f, "below the driver's band");
        TEST_ASSERT_TRUE_MESSAGE(cue.frequency <= 2600.0f,
                                 "into the ear's peak-sensitivity region");
    }
}

void test_tone_goes_continuous_on_target() {
    ToneMap m = makeToneMap();
    const ToneCue out = m.map(0.4f, false);
    TEST_ASSERT_FALSE(out.continuous);
    TEST_ASSERT_TRUE(out.periodMs > 0);

    for (float err : {0.0f, 0.05f, 0.10f}) {
        const ToneCue in = m.map(err, false);
        TEST_ASSERT_TRUE_MESSAGE(in.continuous, "should be continuous in tolerance");
        TEST_ASSERT_TRUE(in.onTarget);
        TEST_ASSERT_FLOAT_WITHIN(1.0f, 2600.0f, in.frequency);
    }
}

void test_tone_pulse_rate_quickens_and_pattern_carries_the_sign() {
    ToneMap m = makeToneMap();
    TEST_ASSERT_TRUE(m.map(4.0f, false).periodMs > m.map(0.5f, false).periodMs);

    // Sign shows up as one beep versus two, leaving pitch free for magnitude.
    TEST_ASSERT_EQUAL_UINT8(1, m.map(+2.0f, true).pulses);
    TEST_ASSERT_EQUAL_UINT8(2, m.map(-2.0f, true).pulses);
    // An unsigned quantity such as total tilt never claims a direction.
    TEST_ASSERT_EQUAL_UINT8(1, m.map(-2.0f, false).pulses);

    // A pair must still fit inside its own period, or the rhythm smears.
    for (float err = 4.0f; err > 0.15f; err -= 0.1f) {
        const ToneCue cue = m.map(-err, true);
        TEST_ASSERT_TRUE_MESSAGE(cue.onMs * 2 + cue.gapMs <= cue.periodMs,
                                 "beep pair overruns its period");
    }
}

void test_tone_scheduler_paces_beeps_and_holds_a_continuous_tone() {
    ToneMap m = makeToneMap();
    ToneScheduler sched;

    // Pulsed: exactly one beep per period, at the period rate.
    const ToneCue pulsed = m.map(2.0f, false);
    int beeps = 0;
    for (uint32_t t = 0; t < 2000; ++t) {
        if (sched.update(pulsed, t).play) ++beeps;
    }
    const int expected = 2000 / pulsed.periodMs;
    TEST_ASSERT_INT_WITHIN_MESSAGE(1, expected, beeps, "wrong beep cadence");

    // Continuous: started once, then left alone. Retriggering an unbroken tone
    // every frame would click at frame rate.
    sched.reset();
    const ToneCue solid = m.map(0.0f, false);
    int starts = 0;
    for (uint32_t t = 0; t < 2000; ++t) {
        if (sched.update(solid, t).play) ++starts;
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, starts, "continuous tone is being retriggered");
}

void test_tone_scheduler_falls_silent_and_recovers() {
    ToneMap m = makeToneMap();
    ToneScheduler sched;
    uint32_t t = 0;

    for (; t < 500; ++t) sched.update(m.map(2.0f, false), t);

    // A silent cue, the reading having become untrustworthy, must actively stop.
    const ToneScheduler::Action off = sched.update(ToneCue{}, t++);
    TEST_ASSERT_TRUE_MESSAGE(off.stop, "silence did not stop the speaker");
    for (int i = 0; i < 200; ++i) {
        const ToneScheduler::Action a = sched.update(ToneCue{}, t++);
        TEST_ASSERT_FALSE(a.play);
    }

    // And it must come back once there is something to say again.
    int beeps = 0;
    for (int i = 0; i < 1000; ++i) {
        if (sched.update(m.map(2.0f, false), t++).play) ++beeps;
    }
    TEST_ASSERT_TRUE_MESSAGE(beeps > 0, "tone never resumed");
}

// -----------------------------------------------------------------------------
//  The end-to-end claim: bias + scale error + misalignment + noise, all removed.
// -----------------------------------------------------------------------------
void test_full_pipeline_reaches_a_tenth_of_a_degree() {
    const Vec3  bias{0.028f, -0.022f, 0.035f};
    const Vec3  gain{1.012f, 0.991f, 1.008f};
    const float misalignX = 0.55f, misalignY = -0.40f;  // deg, die vs case

    auto sensor = [&](float trueX, float trueY) {
        return imperfect(poseFlat(trueX + misalignX, trueY + misalignY), bias, gain);
    };

    // 1. Flip calibration.
    AxisCal cal;
    for (int axis = 0; axis < 3; ++axis) {
        Vec3 up{}, down{};
        up[axis]   = 1.0f;
        down[axis] = -1.0f;
        cal.applyFlipPair(axis, imperfect(up, bias, gain), imperfect(down, bias, gain));
    }

    Inclinometer inc;
    inc.setAxisCal(cal);
    inc.setFace(Face{2, 1.0f});

    // 2. Reversal on a surface that is itself out by 0.7 / -0.25 deg.
    const float surfX = 0.70f, surfY = -0.25f;
    ReversalCalibration rev;
    rev.begin(Face{2, 1.0f});
    rev.capture(cal.apply(sensor(surfX, surfY)).normalized());
    rev.capture(cal.apply(sensor(-surfX, -surfY)).normalized());
    inc.setZeroOffsets(rev.errorDeg());

    // 3. Now measure a genuinely level surface, and some real slopes.
    const float cases[][2] = {{0.0f, 0.0f}, {1.5f, -2.0f}, {-10.0f, 4.0f}, {30.0f, 0.0f}};
    for (const auto& t : cases) {
        const LevelReading r = inc.solveUnit(cal.apply(sensor(t[0], t[1])).normalized());
        TEST_ASSERT_TRUE(r.valid);
        TEST_ASSERT_FLOAT_WITHIN(0.1f, t[0], r.tiltA);
        TEST_ASSERT_FLOAT_WITHIN(0.1f, t[1], r.tiltB);
    }
}

// -----------------------------------------------------------------------------
void setUp() {}
void tearDown() {}

int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_axis_elevation_is_exact);
    RUN_TEST(test_axes_are_independent);

    RUN_TEST(test_flip_calibration_recovers_bias_and_gain);
    RUN_TEST(test_flip_calibration_rejects_bad_poses);

    RUN_TEST(test_reversal_separates_instrument_error_from_surface);
    RUN_TEST(test_reversal_offsets_null_the_reading);

    RUN_TEST(test_zero_button_levels_against_an_arbitrary_surface);
    RUN_TEST(test_face_detection_follows_gravity);
    RUN_TEST(test_solve_rejects_acceleration);

    RUN_TEST(test_protractor_measures_the_turn);
    RUN_TEST(test_protractor_is_axis_agnostic);
    RUN_TEST(test_protractor_miter_for_a_square_corner);

    RUN_TEST(test_settled_capture_averages_the_noise_away);
    RUN_TEST(test_settled_capture_rejects_a_nudge);
    RUN_TEST(test_stability_detector_separates_still_from_moving);
    RUN_TEST(test_stability_flag_does_not_chatter_on_the_boundary);
    RUN_TEST(test_steady_readout_holds_the_last_digit);
    RUN_TEST(test_steady_readout_tracks_a_slow_ramp);
    RUN_TEST(test_damping_presets_settle_below_their_stability_threshold);
    RUN_TEST(test_filter_rejects_vibration_rather_than_tracking_it);
    RUN_TEST(test_damping_stays_responsive_to_a_real_move);
    RUN_TEST(test_adaptive_filter_is_still_when_still_and_quick_when_moved);

    RUN_TEST(test_tone_pitch_rises_monotonically_toward_level);
    RUN_TEST(test_tone_gives_every_halving_the_same_audible_step);
    RUN_TEST(test_tone_stays_in_the_speakers_usable_band);
    RUN_TEST(test_tone_goes_continuous_on_target);
    RUN_TEST(test_tone_does_not_chatter_at_the_tolerance_boundary);
    RUN_TEST(test_tone_beeps_stay_short_enough_to_read_as_pulses);
    RUN_TEST(test_tone_pulse_rate_quickens_and_pattern_carries_the_sign);
    RUN_TEST(test_tone_scheduler_paces_beeps_and_holds_a_continuous_tone);
    RUN_TEST(test_tone_scheduler_falls_silent_and_recovers);

    RUN_TEST(test_full_pipeline_reaches_a_tenth_of_a_degree);

    return UNITY_END();
}
