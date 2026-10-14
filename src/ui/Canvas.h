#pragma once
// -----------------------------------------------------------------------------
//  Canvas: the off-screen frame buffer every app draws into.
//
//  Apps draw only into this canvas and never write to the panel. The framework
//  clears it, the app draws a whole frame, and the framework pushes the frame
//  in one go, so nothing tears or flickers. Canvas derives from M5Canvas, so
//  the full LovyanGFX API is available next to the helpers below.
// -----------------------------------------------------------------------------
#include <M5Unified.h>

#include "ui/Theme.h"

namespace sd::ui {

class Canvas : public M5Canvas {
public:
    Canvas() : M5Canvas(&M5.Display) {}

    /// Allocates the frame buffer in internal SRAM, or in PSRAM if SRAM is
    /// full. Sprite pushes from PSRAM are noticeably slower.
    bool allocate(int w, int h);

    int  w() const { return _w; }
    int  h() const { return _h; }

    // -- text helpers; (x, y) is the anchor that `datum` names -------------
    void textAt(int x, int y, const char* s, uint16_t colour,
                const lgfx::IFont* font, textdatum_t datum = middle_center);
    void textf(int x, int y, uint16_t colour, const lgfx::IFont* font,
               textdatum_t datum, const char* fmt, ...)
        __attribute__((format(printf, 7, 8)));

    /// Draws a degree sign as a ring. The seven-segment font has no degree
    /// character.
    void degreeMark(int x, int y, int radius, uint16_t colour);

    /// Horizontal hairline at `y`, inset by `pad` on both sides.
    void rule(int y, uint16_t colour, int pad = 0);

private:
    int _w = 0, _h = 0;
};

}  // namespace sd::ui
