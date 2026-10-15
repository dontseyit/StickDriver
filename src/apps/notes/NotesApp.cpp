// -----------------------------------------------------------------------------
//  NOTES shows notes written from a phone.
//
//  A phone types the note, and the device holds it and shows it on a screen
//  you can prop up and read across a room.
//
//  CONSOLE runs the access point and the server. The pages that read and write
//  notes are in NotesPages.cpp beside this file. This app only reads the store
//  and needs no radio, so a note can be read with the network down.
//
//  Both files reach the store through services/NoteStore.h. One app runs at a
//  time, so no note arrives while NOTES is on screen.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "core/AppManager.h"
#include "mathx/NoteText.h"
#include "services/NoteStore.h"
#include "ui/FontTr.h"
#include "ui/Widgets.h"

#include <M5Unified.h>

#include <cstdio>
#include <cstring>

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "notes",
    .title    = "NOTES",
    .subtitle = "read what you wrote",
    .group    = "MISC",
    .order    = 120,
    .needs    = caps(Cap::Display),
    .rotation = 1,
    // The web server is synchronous, and a request waits for the next poll.
    // 1000 Hz is above the loop's own rate, so the app ticks on every loop.
    .tickHz   = 1000,
    .drawHz   = 8,
    .accent   = ui::theme::kAccent,
    .what     = "The notes this device is holding, to read on the panel or hold up for somebody across a room. Writing them is CONSOLE's job.",
    .how      = "A opens what is selected, B moves. A again holds it up big.",
    .care     = "Turkish is kept; anything else becomes ?.",
};

/// How long the way out stays on screen before the note gets the panel.
constexpr uint32_t kShowHintMs = 2500;

enum Screen : uint8_t { kList = 0, kRead, kShow };

/// Note text is drawn in ui::FontTr at three sizes. It is the only font here
/// with Turkish glyphs, and ui/FontTr.h says where they come from. The
/// FreeSans faces stop at 0x7E and would draw Turkish letters as boxes.
constexpr int kShowSizes[] = {3, 2, 1};
constexpr int kShowSizeCount = static_cast<int>(sizeof(kShowSizes) /
                                                sizeof(kShowSizes[0]));
/// FontTr is 8x16, so a line is sixteen pixels times whatever it is scaled by.
constexpr int kTrLineH = 16;

class NotesApp : public App {
public:
    void onStop() override {
        // The presentation screen turns the chrome off. Turn it back on here
        // in case the app exits from that screen.
        apps().setChrome(true);
    }

    void onTick(uint32_t) override {
        // Mount the store only after the first frame is on screen. The first
        // mount formats the filesystem and blocks for a few seconds.
        if (!_drawn) return;
        if (!_booted) { boot(); return; }
    }

    bool onEvent(const InputEvent& ev) override {
        switch (_screen) {
            case kList:
                // Leave a held A to the framework. The list is the first
                // screen, so the framework handles leaving it.
                if (ev.click(Btn::B)) { _list.next(); return true; }
                if (ev.click(Btn::A)) { open(); return true; }
                return false;

            case kRead:
                if (ev.longPress(Btn::A)) { _screen = kList; return true; }
                if (ev.click(Btn::B)) { scroll(); return true; }
                if (ev.click(Btn::A)) { toShow(); return true; }
                return false;

            case kShow:
                // Any button returns to the note.
                if (ev.click(Btn::A) || ev.click(Btn::B) ||
                    ev.longPress(Btn::A)) {
                    apps().setChrome(true);
                    _screen = kRead;
                    return true;
                }
                return false;
        }
        return false;
    }

    void onDraw(ui::Canvas& c) override {
        _drawn = true;
        if (!_booted)      { centred(c, "preparing storage", ui::theme::kDim); return; }
        if (_fault[0])     { centred(c, _fault, ui::theme::kErr); return; }
        switch (_screen) {
            case kList: drawList(c); break;
            case kRead: drawRead(c); break;
            case kShow: drawShow(c); break;
        }
    }

    const char* hintA() const override {
        switch (_screen) {
            case kList: return noteStore().count() ? "A read" : nullptr;
            case kRead: return "A big   hold A list";
            default:    return nullptr;
        }
    }
    const char* hintB() const override {
        switch (_screen) {
            case kList: return noteStore().count() > 1 ? "B next   hold B back"
                                                  : "hold B back";
            case kRead: return _pages > 1 ? "B scroll" : nullptr;
            default:    return nullptr;
        }
    }

    /// Which page of a long note is on the panel.
    const char* badge() const override {
        if (_screen != kRead || !_booted) return nullptr;
        static char buf[16];
        std::snprintf(buf, sizeof(buf), "%d/%d", _page + 1, _pages);
        return buf;
    }
    uint16_t badgeColour() const override { return ui::theme::kCyan; }

private:
    // -- bringing it up -------------------------------------------------------
    void boot() {
        _booted = true;
        if (!noteStore().begin()) {
            std::snprintf(_fault, sizeof(_fault), "%s", noteStore().fault());
            return;
        }
        _list.setCount(noteStore().count());
    }

    // -- moving about ---------------------------------------------------------
    void open() {
        if (noteStore().count() == 0) return;
        const int i = _list.selected();
        if (i < 0 || i >= noteStore().count()) return;

        _openId = noteStore().at(i).id;
        if (!noteStore().read(_openId, _body, sizeof(_body))) {
            apps().toast("could not read it", ui::theme::kErr);
            return;
        }
        _readAt = _body;
        _page   = 0;
        _pages  = 0;   // unmeasured; the first draw walks it
        _screen = kRead;
    }

    void scroll() {
        _readAt = _nextPage;
        if (_readAt == _body) {
            _page = 0;
        } else {
            ++_page;
        }
    }

    void toShow() {
        _showSize  = 0;
        _showSince = millis();
        apps().setChrome(false);
        _screen = kShow;
    }

    // -- screens --------------------------------------------------------------
    static void centred(ui::Canvas& c, const char* s, uint16_t col) {
        c.textAt(c.w() / 2, c.h() / 2, s, col, &fonts::Font2, middle_center);
    }

    void drawList(ui::Canvas& c) {
        if (noteStore().count() == 0) {
            c.textAt(c.w() / 2, 52, "nothing written yet", ui::theme::kDim,
                     &fonts::Font2, middle_center);
            // Name CONSOLE, because notes are written there.
            c.textAt(c.w() / 2, 72, "open CONSOLE to raise the network",
                     ui::theme::kFaint, &fonts::Font0, middle_center);
            c.textAt(c.w() / 2, 84, "and write one from your phone",
                     ui::theme::kFaint, &fonts::Font0, middle_center);
            return;
        }
        _list.draw(c, ui::theme::kBarH, c.h() - ui::theme::kFootH, provide, this,
                   ui::theme::kAccent, &ui::FontTr);
    }

    /// Supplies the list's rows. The menu's signature passes a context, and
    /// this supplier ignores it.
    static void provide(int index, ui::MenuItem& out, void* ctx) {
        (void)ctx;
        if (index < 0 || index >= noteStore().count()) return;
        const NoteStore::Entry& e = noteStore().at(index);
        out.title    = e.title;
        out.subtitle = e.meta[0] ? e.meta : nullptr;
    }

    void drawRead(ui::Canvas& c) {
        constexpr int kLineH = kTrLineH;
        const int     top    = ui::theme::kBarH + 4;
        const int     maxY   = c.h() - ui::theme::kFootH - 2;

        if (_pages == 0) measurePages(c, top, maxY, kLineH);

        const char* stopped = nullptr;
        const int   end = ui::drawWrapped(c, 6, top, c.w() - 12, maxY, kLineH,
                                          _readAt, ui::theme::kText,
                                          &ui::FontTr, &stopped);

        // Take the end of the note and the next page's start from the draw
        // itself, so they always match the wrap.
        _atEnd = (end <= maxY);
        _nextPage = (!_atEnd && stopped && *stopped && stopped != _readAt)
                        ? stopped
                        : _body;
    }

    /// Counts the pages on the frame a note opens. It draws every page in the
    /// background colour, so the count follows the wrap exactly.
    ///
    /// Leave the canvas as it is afterwards. render() has already drawn the
    /// status bar, and a fillSprite here erases it.
    void measurePages(ui::Canvas& c, int top, int maxY, int lineH) {
        int         n = 0;
        const char* p = _body;
        while (*p && n < kMaxPages) {
            const char* stop = nullptr;
            ui::drawWrapped(c, 6, top, c.w() - 12, maxY, lineH, p,
                            ui::theme::kBg, &ui::FontTr, &stop);
            ++n;
            if (!stop || stop == p) break;
            p = stop;
        }
        _pages = n ? n : 1;
    }

    void drawShow(ui::Canvas& c) {
        // Find the largest size that fits by drawing at each size in turn. The
        // canvas is off screen, so a rejected size costs one clear. _showSize
        // keeps the result, so later frames draw once.
        const int bottom = c.h() - 8;
        for (;; ++_showSize) {
            c.fillSprite(ui::theme::kBg);
            c.setTextSize(kShowSizes[_showSize]);
            const int end = ui::drawWrapped(c, 8, 10, c.w() - 16, bottom,
                                            kTrLineH * kShowSizes[_showSize],
                                            _body, ui::theme::kText, &ui::FontTr);
            // The smallest size draws even when the note overflows, and the
            // panel shows its beginning.
            if (end <= bottom || _showSize >= kShowSizeCount - 1) break;
        }
        // Reset the text size to 1. The framework's canvas keeps it, and the
        // next app would inherit it.
        c.setTextSize(1);

        // Show the way out for the first few seconds.
        if (millis() - _showSince < kShowHintMs) {
            c.textAt(c.w() / 2, c.h() - 6, "any button returns", ui::theme::kFaint,
                     &fonts::Font0, middle_center);
        }
    }

    ui::ListMenu _list;

    char _fault[40]{};

    char        _body[kNoteMaxBytes + 1]{};
    const char* _readAt   = nullptr;
    const char* _nextPage = nullptr;
    uint32_t    _openId   = 0;
    uint32_t    _showSince = 0;

    /// Covers the longest note at the smallest font. It also stops measurePages
    /// on a body that does not advance.
    static constexpr int kMaxPages = 99;

    Screen _screen   = kList;
    int    _page     = 0;
    int    _pages    = 1;
    int    _showSize = 0;
    bool   _atEnd    = true;
    bool   _booted   = false;
    bool   _drawn    = false;
};

}  // namespace

SD_REGISTER_APP(NotesApp, kInfo)

}  // namespace sd
