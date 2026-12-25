#pragma once
// -----------------------------------------------------------------------------
//  Shared chrome and widgets. The framework draws the same status bar and
//  footer for every app.
// -----------------------------------------------------------------------------
#include "core/Event.h"
#include "ui/Canvas.h"

namespace sd::ui {

struct StatusInfo {
    const char* title      = "";
    const char* badge      = nullptr;  ///< small right-aligned tag, e.g. "CAL"
    uint16_t    badgeColour = theme::kAccent;
    int         batteryPct = -1;       ///< <0 hides the gauge
    bool        charging   = false;
    /// Library Mode is on. The status bar draws its own tag beside the battery
    /// and leaves `badge` for the running app.
    bool        libraryMode = false;
    uint16_t    accent     = theme::kAccent;
};

/// Draws the status bar across the top. Returns the y of the first free pixel
/// row.
int drawStatusBar(Canvas& c, const StatusInfo& s);

/// Draws button hints along the bottom. Returns the y of the last free pixel
/// row.
int drawFooter(Canvas& c, const char* hintA, const char* hintB);

/// Draws a short-lived message strip over whatever is underneath.
void drawToast(Canvas& c, const char* msg, uint16_t colour);

/// Draws `text` word-wrapped into `w` pixels from (x, y), one line every
/// `lineH`, and returns the y after the last line.
///
/// It never draws past `maxY`. When the text does not fit, the returned y is
/// beyond `maxY`, and HELP uses this to detect an overfull page.
///
/// A newline is a hard break, and an empty line draws as a blank line. A word
/// wider than the line breaks where it stops fitting, for text with no spaces
/// such as an address.
///
/// `stoppedAt`, when given, receives the position in `text` where drawing
/// stopped. That is the end after a complete draw, or else the start of the
/// first line that did not fit. Pass it back as the next call's `text` to page
/// through a long note with no line skipped or drawn twice.
int drawWrapped(Canvas& c, int x, int y, int w, int maxY, int lineH,
                const char* text, uint16_t colour, const lgfx::IFont* font,
                const char** stoppedAt = nullptr);

// -----------------------------------------------------------------------------
//  ListMenu: the scrolling selector used by the launcher and by any app that
//  offers a short list of options.
// -----------------------------------------------------------------------------
struct MenuItem {
    const char* title    = "";
    const char* subtitle = nullptr;
    uint16_t    accent   = 0;  ///< 0 = inherit
};

class ListMenu {
public:
    void setCount(int n);
    int  count() const { return _count; }

    void next();
    void prev();
    int  selected() const { return _sel; }
    void select(int i);

    /// The launcher's keys: B or its repeat moves on, a held A moves back, and
    /// an A click opens the selection. A list whose B or held A already does
    /// something else handles its own keys.
    enum class Action : uint8_t { None, Moved, Opened };
    Action handle(const InputEvent& ev);

    /// `provider` fills in the item for an index. The menu stores no items, so
    /// it can show a registry, a file list or a fixed array without copying.
    using Provider = void (*)(int index, MenuItem& out, void* ctx);

    /// The default `titleFont`, Font2, stops at 0x7E. Pass FontTr for titles
    /// with Turkish letters. The subtitle font is fixed and small, because a
    /// 16 px font on the second line of a 26 px row overlaps the title and the
    /// next row.
    void draw(Canvas& c, int top, int bottom, Provider provider, void* ctx,
              uint16_t accent, const lgfx::IFont* titleFont = &fonts::Font2);

private:
    int _count = 0;
    int _sel   = 0;
    int _top   = 0;  ///< first visible row
};

}  // namespace sd::ui
