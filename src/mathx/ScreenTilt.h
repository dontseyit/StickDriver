#pragma once
// -----------------------------------------------------------------------------
//  A level reading in screen directions.
//
//  M5Unified hands out the StickS3's axes already turned to the board. At
//  rotation 1, the landscape every tool except DIVERS and the launcher draws
//  at, they point:
//
//      screen-right = -Y      screen-up = +X      out of the screen = +Z
//
//  The frame is measured on the device. The inclinometer works in body axes;
//  this file is the one place that turns them into left, right, up and down.
// -----------------------------------------------------------------------------
#include "mathx/Inclinometer.h"

namespace sd {

/// The two tilts of a level reading as the vial draws them.
struct ScreenTilt {
    float across = 0.0f;  ///< deg, positive when the screen's right-hand end is high
    float up     = 0.0f;  ///< deg, positive when the screen's top edge is high
};

/// `tiltA` and `tiltB` in the order `face.planeAxes()` gives them.
///
/// Whichever screen axis points at the sky drops out, and the out-of-screen
/// axis takes its slot, positive towards right or up. Upright, `up` is then the
/// screen leaning back; on its end, `across` is.
inline ScreenTilt screenTilt(const Face& face, float tiltA, float tiltB) {
    int a, b;
    face.planeAxes(a, b);
    const auto elevation = [&](int axis) { return axis == a ? tiltA : tiltB; };

    ScreenTilt t;
    t.across = (face.axis == 1) ? elevation(2) : -elevation(1);
    t.up     = (face.axis == 0) ? elevation(2) : elevation(0);
    return t;
}

/// How the device is resting, for the pose `face` names.
inline const char* poseName(const Face& face) {
    switch (face.axis) {
        case 0:  return (face.sign > 0) ? "UPRIGHT" : "UPSIDE DOWN";
        case 1:  return "ON END";
        default: return (face.sign > 0) ? "FLAT" : "FACE DOWN";
    }
}

}  // namespace sd
