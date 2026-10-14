#pragma once
// -----------------------------------------------------------------------------
//  Picks the text colour that reads on a given background.
//
//  Chips and toasts are filled with a colour the app chooses. Their text takes
//  whichever of two colours reads on that fill, so a dark fill gets light text.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

/// Returns the perceived brightness of an RGB565 colour, 0 to 255. It uses the
/// sRGB luma weights scaled to integers out of 256.
constexpr int luma565(uint16_t c) {
    const int r = ((c >> 11) & 0x1F) * 255 / 31;
    const int g = ((c >> 5) & 0x3F) * 255 / 63;
    const int b = (c & 0x1F) * 255 / 31;
    return (r * 54 + g * 183 + b * 19) >> 8;
}

/// Returns `dark` on a light background and `light` on a dark one. The
/// threshold is luma 100, below the midpoint, so a mid red such as kErr
/// (luma 116) gets dark text.
constexpr uint16_t readableOn(uint16_t bg, uint16_t light, uint16_t dark) {
    return luma565(bg) >= 100 ? dark : light;
}

}  // namespace sd
