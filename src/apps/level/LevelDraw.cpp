// -----------------------------------------------------------------------------
//  LEVEL: drawing code for LevelApp. The display is 240 x 135 in landscape.
//  Without the status bar and footer, 240 x 108 is drawable.
// -----------------------------------------------------------------------------
#include "apps/level/LevelApp.h"

#include "mathx/Capture.h"
#include "mathx/ScreenTilt.h"

#include <cstdio>

namespace sd::level {

namespace {

constexpr int kTop = ui::theme::kBarH + 2;

/// Formats an angle with two decimals once settled and one before.
void angleText(char* out, size_t n, float deg, bool settled) {
    std::snprintf(out, n, settled ? "%+.2f" : "%+.1f", static_cast<double>(deg));
}

}  // namespace

// -----------------------------------------------------------------------------
//  The vial is a round spirit level that shows both in-plane axes at once.
// -----------------------------------------------------------------------------
void LevelApp::drawVial(ui::Canvas& c, int cx, int cy, int r, float across, float up) {
    const float range = kVialRanges[_vialRangeIdx];

    c.fillCircle(cx, cy, r, ui::theme::kSurface);
    c.drawCircle(cx, cy, r, ui::theme::kLine);

    // Graduation rings at a quarter and a half of full scale, plus a crosshair.
    c.drawCircle(cx, cy, r / 2, ui::theme::kLine);
    c.drawCircle(cx, cy, r / 4, ui::theme::kLine);
    c.drawFastHLine(cx - r, cy, r * 2, ui::theme::kLine);
    c.drawFastVLine(cx, cy - r, r * 2, ui::theme::kLine);

    // The in-tolerance ring has a radius of 0.10 deg of tilt, so its size in
    // pixels changes with the vial range. It is at least 3 px.
    const int tolPx = static_cast<int>(0.10f / range * r);
    c.drawCircle(cx, cy, tolPx < 3 ? 3 : tolPx, ui::theme::kFaint);

    // Real vials run out of travel, so clamp the radius to the wall.
    float bx = across / range, by = -up / range;
    const float mag = std::sqrt(bx * bx + by * by);
    const bool  off = mag > 1.0f;
    if (off) { bx /= mag; by /= mag; }

    const int px = cx + static_cast<int>(bx * (r - 8));
    const int py = cy + static_cast<int>(by * (r - 8));

    const bool  level  = !off && std::sqrt(across * across + up * up) < 0.10f;
    const uint16_t col = moving() ? ui::theme::kDim
                         : level  ? ui::theme::kOk
                                  : ui::theme::kCyan;

    c.fillCircle(px, py, 7, col);
    c.drawCircle(px, py, 7, ui::theme::kBg);
    if (level) c.drawCircle(cx, cy, tolPx < 3 ? 3 : tolPx, ui::theme::kOk);
}

// -----------------------------------------------------------------------------
//  Tone meter. Five rising bars fill in step with the pitch, so the user can
//  confirm what they just heard.
// -----------------------------------------------------------------------------
void LevelApp::drawToneMeter(ui::Canvas& c, int x, int y) {
    if (_toneIdx == 0) return;

    const bool     live = !_toneCue.silent();
    const uint16_t col  = !live            ? ui::theme::kFaint
                          : _toneCue.onTarget ? ui::theme::kOk
                                              : ui::theme::kCyan;
    const int lit = live ? 1 + static_cast<int>(_toneCue.progress * 4.99f) : 0;

    for (int i = 0; i < 5; ++i) {
        const int h = 2 + i * 2;
        const int bx = x + i * 4;
        const int by = y - h;
        if (i < lit) c.fillRect(bx, by, 3, h, col);
        else         c.drawRect(bx, by, 3, h, ui::theme::kLine);
    }
}

// -----------------------------------------------------------------------------
//  LEVEL screen
// -----------------------------------------------------------------------------
void LevelApp::drawLevel(ui::Canvas& c) {
    const bool settled = _stability.stable() && !moving();
    const ScreenTilt now   = screenTilt(_reading.face, _reading.tiltA, _reading.tiltB);
    const ScreenTilt shown = screenTilt(_reading.face, _rdA.value(), _rdB.value());

    // ---- vial, left ---------------------------------------------------------
    const int r  = 44;
    const int cx = 4 + r;
    const int cy = kTop + 46;
    drawVial(c, cx, cy, r, now.across, now.up);
    c.textf(cx, cy + r + 8, ui::theme::kFaint, &fonts::Font0, middle_center,
            "+/-%.0f deg", static_cast<double>(kVialRanges[_vialRangeIdx]));

    // ---- numbers, right -----------------------------------------------------
    const int nx = 106;
    char      buf[24];
    const uint16_t numCol = moving() ? ui::theme::kDim : ui::theme::kText;

    c.textAt(nx, kTop + 8, "L-R", ui::theme::kCyan, &fonts::Font0, middle_left);
    angleText(buf, sizeof(buf), shown.across, settled);
    c.textAt(nx + 22, kTop + 12, buf, numCol, &fonts::FreeSansBold12pt7b, middle_left);
    c.degreeMark(c.w() - 8, kTop + 5, 2, numCol);

    c.textAt(nx, kTop + 36, "U-D", ui::theme::kCyan, &fonts::Font0, middle_left);
    angleText(buf, sizeof(buf), shown.up, settled);
    c.textAt(nx + 22, kTop + 40, buf, numCol, &fonts::FreeSansBold12pt7b, middle_left);
    c.degreeMark(c.w() - 8, kTop + 33, 2, numCol);

    c.drawFastHLine(nx, kTop + 56, c.w() - nx - 4, ui::theme::kLine);

    // Show the slope in mm/m next to the angle. Builders shim to mm/m.
    const float slope = std::tan(toRad(_rdTotal.value())) * 1000.0f;
    c.textf(nx, kTop + 66, ui::theme::kDim, &fonts::Font0, middle_left,
            "tilt %.2f deg", static_cast<double>(_rdTotal.value()));
    c.textf(nx, kTop + 78, ui::theme::kDim, &fonts::Font0, middle_left,
            "     %.1f mm/m", static_cast<double>(slope));

    // ---- state line ---------------------------------------------------------
    const char*    state = moving() ? "MOVING" : settled ? "STABLE" : "settling";
    const uint16_t sc    = moving() ? ui::theme::kErr
                           : settled ? ui::theme::kOk
                                     : ui::theme::kWarn;
    c.fillCircle(nx + 3, kTop + 92, 3, sc);
    c.textAt(nx + 11, kTop + 92, state, sc, &fonts::Font0, middle_left);
    if (_toneIdx) {
        drawToneMeter(c, c.w() - 22, kTop + 97);
    } else {
        c.textAt(c.w() - 4, kTop + 92, poseName(_reading.face), ui::theme::kFaint,
                 &fonts::Font0, middle_right);
    }
}

// -----------------------------------------------------------------------------
//  PROTRACTOR screen
// -----------------------------------------------------------------------------
void LevelApp::drawAngleArc(ui::Canvas& c, int x, int y, int w, int h, float deg) {
    // Draw the vertex at bottom left, the reference ray along the bottom and
    // the measured ray opening anticlockwise, as an angle is drawn on paper.
    const int vx  = x + 6;
    const int vy  = y + h - 8;
    const int len = (w < h ? w : h) - 12;

    c.drawLine(vx, vy, vx + len, vy, ui::theme::kFaint);

    const float t  = toRad(deg > 180.0f ? 180.0f : deg);
    const int   ex = vx + static_cast<int>(std::cos(t) * len);
    const int   ey = vy - static_cast<int>(std::sin(t) * len);
    c.drawLine(vx, vy, ex, ey, ui::theme::kCyan);
    c.drawLine(vx, vy - 1, ex, ey - 1, ui::theme::kCyan);

    // Mark the angle with an arc of radius len / 3.
    const int ar = len / 3;
    for (float s = 0.0f; s < t; s += 0.02f) {
        c.drawPixel(vx + static_cast<int>(std::cos(s) * ar),
                    vy - static_cast<int>(std::sin(s) * ar), ui::theme::kCyan);
    }
    c.fillCircle(vx, vy, 3, ui::theme::kAccent);
}

void LevelApp::drawProtractor(ui::Canvas& c) {
    const bool settled = _stability.stable() && !moving();

    if (!_prot.hasReference()) {
        c.textAt(c.w() / 2, kTop + 30, "NO REFERENCE", ui::theme::kWarn,
                 &fonts::FreeSansBold12pt7b, middle_center);
        c.textAt(c.w() / 2, kTop + 56, "rest on the first face,",
                 ui::theme::kDim, &fonts::Font0, middle_center);
        c.textAt(c.w() / 2, kTop + 68, "press A, then rotate to the second",
                 ui::theme::kDim, &fonts::Font0, middle_center);
        c.textAt(c.w() / 2, kTop + 86, "the angle is read between the two",
                 ui::theme::kFaint, &fonts::Font0, middle_center);
        return;
    }

    // The arc follows the live angle and the number shows the steadied one.
    drawAngleArc(c, 2, kTop, 96, 100, _protResult.included);
    const float ang = _rdAngle.value();

    const int nx = 104;
    char      buf[16];
    std::snprintf(buf, sizeof(buf), settled ? "%.2f" : "%.1f",
                  static_cast<double>(ang));

    c.textAt(nx, kTop + 4, "INCLUDED", ui::theme::kCyan, &fonts::Font0, top_left);
    c.setFont(&fonts::FreeSansBold18pt7b);
    const int tw = c.textWidth(buf);
    c.textAt(nx, kTop + 34, buf, moving() ? ui::theme::kDim : ui::theme::kText,
             &fonts::FreeSansBold18pt7b, middle_left);
    c.degreeMark(nx + tw + 6, kTop + 24, 3, ui::theme::kText);

    c.drawFastHLine(nx, kTop + 52, c.w() - nx - 4, ui::theme::kLine);

    // The miter is the saw setting. Two cuts of (180 - included)/2 close a
    // corner of that angle.
    c.textf(nx, kTop + 62, ui::theme::kAccent, &fonts::Font0, middle_left,
            "miter  %.2f", static_cast<double>((180.0f - ang) * 0.5f));
    c.textf(nx, kTop + 74, ui::theme::kDim, &fonts::Font0, middle_left,
            "compl  %+.2f", static_cast<double>(90.0f - ang));
    c.textf(nx, kTop + 86, ui::theme::kDim, &fonts::Font0, middle_left,
            "suppl  %.2f", static_cast<double>(180.0f - ang));

    if (!settled && !_hold) {
        c.textAt(nx, kTop + 98, "settling...", ui::theme::kWarn, &fonts::Font0,
                 middle_left);
    }
    drawToneMeter(c, c.w() - 22, kTop + 103);
}

// -----------------------------------------------------------------------------
//  ROTATION screen. It shows the gyro angle with its drift bound and, when
//  gravity can see the rotation, a gravity cross-check.
// -----------------------------------------------------------------------------
void LevelApp::drawRotation(ui::Canvas& c) {
    if (_rotCal) {
        c.textAt(c.w() / 2, 44, "HOLD STILL", ui::theme::kWarn, &fonts::Font2,
                 middle_center);

        const int barW = c.w() - 60;
        c.drawRoundRect(30, 62, barW, 8, 2, ui::theme::kLine);
        c.fillRoundRect(30, 62, barW * _gyroCal.count() / GyroCal::kNeeded, 8, 2,
                        ui::theme::kAccent);

        c.textAt(c.w() / 2, 86, "measuring the gyro's own zero",
                 ui::theme::kFaint, &fonts::Font0, middle_center);
        return;
    }

    // -- axis and drift bound -------------------------------------------------
    char lhs[28];
    if (_rotAxis == RotAxis::Auto && _gauge.lockedAxis() >= 0) {
        std::snprintf(lhs, sizeof(lhs), "about %s", kRotAxisName[2 + _gauge.lockedAxis()]);
    } else {
        std::snprintf(lhs, sizeof(lhs), "about %s",
                      kRotAxisName[static_cast<int>(_rotAxis)]);
    }
    c.textAt(6, 22, lhs, ui::theme::kDim, &fonts::Font0, middle_left);

    c.textf(c.w() - 6, 22, ui::theme::kFaint, &fonts::Font0, middle_right,
            "+/- %.1f", static_cast<double>(_gauge.driftBoundDeg()));
    c.degreeMark(c.w() - 4, 19, 2, ui::theme::kFaint);
    c.rule(30, ui::theme::kLine, 4);

    // -- the number -----------------------------------------------------------
    char num[16];
    std::snprintf(num, sizeof(num), "%.1f",
                  static_cast<double>(_gauge.sweptDeg()));
    c.setFont(&fonts::FreeSansBold24pt7b);
    const int tw = c.textWidth(num);
    const int nx = (c.w() - tw) / 2 - 6;
    c.textAt(nx, 62, num, _gauge.moving() ? ui::theme::kAccent : ui::theme::kText,
             &fonts::FreeSansBold24pt7b, middle_left);
    c.degreeMark(nx + tw + 8, 48, 3, ui::theme::kText);

    // -- rate and revolutions -------------------------------------------------
    c.textf(6, 94, ui::theme::kDim, &fonts::Font0, middle_left, "%.0f deg/s",
            static_cast<double>(_gauge.rateDps()));
    c.textf(c.w() - 6, 94, ui::theme::kDim, &fonts::Font0, middle_right,
            "%.2f turns", static_cast<double>(_gauge.turns()));

    // -- gravity cross-check --------------------------------------------------
    if (_gauge.gravityCanSee(_gravity)) {
        const float grav = _gauge.gravityDeg(_gravity);
        const float mine = std::fabs(_gauge.sweptDeg());
        const bool  agree = std::fabs(grav - mine) < 2.0f;
        c.textf(c.w() / 2, 110, agree ? ui::theme::kOk : ui::theme::kErr,
                &fonts::Font0, middle_center, "gravity agrees: %.1f", 
                static_cast<double>(grav));
    } else {
        c.textAt(c.w() / 2, 110, "gravity cannot see this rotation",
                 ui::theme::kFaint, &fonts::Font0, middle_center);
    }
}

// -----------------------------------------------------------------------------
//  In-app menu
// -----------------------------------------------------------------------------
void LevelApp::drawMenu(ui::Canvas& c) {
    static char rangeLabel[24];
    std::snprintf(rangeLabel, sizeof(rangeLabel), "+/-%.0f deg full scale",
                  static_cast<double>(kVialRanges[_vialRangeIdx]));

    static char dampLabel[40];
    std::snprintf(dampLabel, sizeof(dampLabel), "%s - %s",
                  kDamping[_dampIdx].name, kDamping[_dampIdx].detail);

    static char toneLabel[16];
    std::snprintf(toneLabel, sizeof(toneLabel), "Tone: %s", kToneName[_toneIdx]);

    struct Ctx {
        LevelApp*   self;
        const char* range;
        const char* damp;
        const char* tone;
    } ctx{this, rangeLabel, dampLabel, toneLabel};

    auto provide = [](int i, ui::MenuItem& out, void* p) {
        auto* cx = static_cast<Ctx*>(p);
        switch (i) {
            case kMenuHold:
                out.title    = cx->self->_hold ? "Hold: ON" : "Hold: off";
                out.subtitle = "freeze the reading";
                break;
            case kMenuTone:
                out.title    = cx->tone;
                out.subtitle = "pitch rises as you near level";
                out.accent   = cx->self->_toneIdx ? ui::theme::kOk : 0;
                break;
            case kMenuToneSrc:
                out.title    = "Tone tracks";
                out.subtitle = kToneSrcName[cx->self->_toneSrcIdx];
                break;
            case kMenuDamping:
                out.title    = "Damping";
                out.subtitle = cx->damp;
                break;
            case kMenuRotAxis:
                out.title    = "Rotation axis";
                out.subtitle = kRotAxisName[static_cast<int>(cx->self->_rotAxis)];
                break;
            case kMenuReversal:
                out.title    = "Reversal zero";
                out.subtitle = "2 poses - cancels instrument error";
                break;
            case kMenuFlip:
                out.title    = "Flip axis calibration";
                out.subtitle = "6 poses - cancels bias and scale";
                break;
            case kMenuRange:
                out.title    = "Vial range";
                out.subtitle = cx->range;
                break;
            default:
                out.title    = "Clear calibration";
                out.subtitle = "back to factory readings";
                out.accent   = ui::theme::kErr;
                break;
        }
    };

    _menu.draw(c, kTop, c.h() - ui::theme::kFootH - 2, provide, &ctx,
               ui::theme::kCyan);
}

// -----------------------------------------------------------------------------
//  Calibration wizard
// -----------------------------------------------------------------------------
void LevelApp::drawWizard(ui::Canvas& c) {
    const int      n    = wizardStepCount();
    const WizStep& step = wizardStep(_wizardStep);

    // One pip per step across the top shows progress.
    for (int i = 0; i < n; ++i) {
        const int x = 6 + i * 12;
        c.fillRoundRect(x, kTop + 2, 9, 4, 2,
                        (i < _wizardStep)  ? ui::theme::kOk
                        : (i == _wizardStep) ? ui::theme::kCyan
                                             : ui::theme::kLine);
    }
    c.textf(c.w() - 4, kTop + 4, ui::theme::kFaint, &fonts::Font0, middle_right,
            "%d/%d", _wizardStep + 1, n);

    c.textAt(c.w() / 2, kTop + 24, step.prompt, ui::theme::kText,
             &fonts::FreeSansBold12pt7b, middle_center);
    c.textAt(c.w() / 2, kTop + 42, step.detail, ui::theme::kDim, &fonts::Font0,
             middle_center);

    const int barY = kTop + 60;
    const int barW = c.w() - 40;

    if (_capture.running()) {
        c.drawRect(20, barY, barW, 10, ui::theme::kLine);
        c.fillRect(21, barY + 1, static_cast<int>((barW - 2) * _capture.progress()),
                   8, ui::theme::kCyan);
        c.textAt(c.w() / 2, barY + 24, "averaging - do not touch",
                 ui::theme::kCyan, &fonts::Font0, middle_center);
        return;
    }

    if (_capture.state() == SettledCapture::State::Disturbed) {
        c.textAt(c.w() / 2, barY + 4, "DISTURBED - press A to retry",
                 ui::theme::kErr, &fonts::Font0, middle_center);
    } else if (!poseMatches(step)) {
        c.textAt(c.w() / 2, barY + 4, "not in that orientation yet",
                 ui::theme::kWarn, &fonts::Font0, middle_center);
    } else if (!_stability.stable()) {
        c.textf(c.w() / 2, barY + 4, ui::theme::kWarn, &fonts::Font0, middle_center,
                "settling  %.2f deg", static_cast<double>(_stability.spreadDeg()));
    } else {
        c.textAt(c.w() / 2, barY + 4, "READY - press A", ui::theme::kOk,
                 &fonts::Font0, middle_center);
    }

    // Show the live gravity components.
    c.textf(c.w() / 2, barY + 22, ui::theme::kFaint, &fonts::Font0, middle_center,
            "g  %+.3f  %+.3f  %+.3f", static_cast<double>(_gravity.x),
            static_cast<double>(_gravity.y), static_cast<double>(_gravity.z));

    if (_wizResult[0]) {
        c.textAt(c.w() / 2, barY + 34, _wizResult, ui::theme::kOk, &fonts::Font0,
                 middle_center);
    }
}

}  // namespace sd::level
