#pragma once
// -----------------------------------------------------------------------------
//  FontTr: an 8x16 bitmap font for ASCII and the twelve Turkish letters.
//
//  M5GFX ships only ASCII fonts (up to 0x7E) and CJK fonts of 17 to 33 MB, and
//  neither kind covers Turkish. Turkish needs upper and lower case C-cedilla,
//  G-breve, S-cedilla, and O and U with diaeresis, plus dotted capital I and
//  dotless small i.
//
//  The font composes each of the twelve from a CP437 ASCII letter and one
//  shared set of marks. CP437's own accented glyphs use different letterforms,
//  so a word that mixes them with plain letters shows two different c's.
//
//  tools/make_tr_font.py generates the 1.9 KB of data. It prints any glyph as
//  ASCII art for placing the marks.
// -----------------------------------------------------------------------------
#include <M5Unified.h>

namespace sd::ui {

/// Fixed-width 8x16 font. Pass it to any Canvas text call. M5GFX decodes UTF-8
/// itself, so UTF-8 text draws without conversion.
extern const lgfx::BDFfont FontTr;

}  // namespace sd::ui
