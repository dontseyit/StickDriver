// -----------------------------------------------------------------------------
//  NotesPages: the CONSOLE pages that read and write notes from a phone.
//
//  A phone writes notes here, over CONSOLE's network, and NOTES shows them on
//  the panel. Both reach the store through services/NoteStore.h. No note
//  arrives while NOTES is on screen, so its list is current when it opens.
//
//  Bodies stream through the HTML escape in chunks, so a 2 KB note needs no
//  buffer. mathx/NoteText.h describes the escape.
//
//  The pages sit under /notes. The root is the console's front page.
// -----------------------------------------------------------------------------
#include "mathx/NoteText.h"
#include "services/NoteStore.h"
#include "web/Console.h"

namespace sd {
namespace {
/// Styles the text box, and the note text inside the frame's `.card`.
const char kNotesCss[] PROGMEM =
    "textarea{width:100%;height:8.5em;padding:10px;border-radius:8px;"
    "resize:vertical;background:#161a22;color:#e6edf3;border:1px solid #2a313d;"
    "font:inherit}"
    "textarea:focus{outline:2px solid #ffb300;border-color:transparent}"
    ".card pre{margin:0 0 10px;white-space:pre-wrap;word-wrap:break-word;"
    "font:inherit}";

const char kNotesTop[] PROGMEM =
    "<h1>NOTES</h1>"
    "<form method=post action=/notes/add>"
    "<textarea name=b maxlength=2048 autofocus "
    "placeholder=\"Type a note. The first line becomes its title on the device.\">"
    "</textarea>"
    "<button class=save>Save to device</button></form>";

const char kNotesNote[] PROGMEM =
    "<p class=foot>Stored on the device, not here. Turkish is kept &mdash; "
    "<b>\xc3\xa7 \xc4\x9f \xc4\xb1 \xc4\xb0 \xc3\xb6 \xc5\x9f \xc3\xbc</b> and their capitals all have "
    "glyphs on the panel. Anything else becomes <b>?</b>, because a note that "
    "reads differently in two places is worse than one that reads plainly in "
    "both.</p>";

/// Sends one note, one chunk at a time.
void sendNote(WebOut& out, uint32_t id) {
    static char body[kNoteMaxBytes + 1];
    if (!noteStore().read(id, body, sizeof(body))) return;

    out.put("<div class=card><pre>");
    out.escaped(body);
    out.putf("</pre><form method=post action=/notes/del>"
             "<input type=hidden name=id value=%lu>"
             "<button class=del>delete</button></form></div>",
             static_cast<unsigned long>(id));
}

// -----------------------------------------------------------------------------
void notesPage(Page& p) {
    // This page may be the first to use the store, so it mounts the store.
    noteStore().begin();
    p.open();

    WebOut& out = p.out();
    out.put(kNotesTop);

    const int n = noteStore().count();
    if (n == 0) {
        out.put("<p class=sub style=margin-top:18px>No notes yet.</p>");
        return;
    }

    out.putf("<p class=sub style=margin-top:18px>%d note%s &middot; "
             "%lu bytes free on the device</p>",
             n, n == 1 ? "" : "s",
             static_cast<unsigned long>(noteStore().freeBytes()));
    for (int i = 0; i < n && !out.gone(); ++i) {
        sendNote(out, noteStore().at(i).id);
    }
}

void addPage(Page& p) {
    noteStore().begin();
    if (p.srv().hasArg("b")) {
        const String& b = p.srv().arg("b");
        noteStore().add(b.c_str(), b.length());
    }
    p.seeOther("/notes");
}

void deletePage(Page& p) {
    noteStore().begin();
    const uint32_t id = p.id();
    if (id) noteStore().remove(id);
    p.seeOther("/notes");
}

// -----------------------------------------------------------------------------
constexpr PageInfo kNotesPage{
    .path   = "/notes",
    .method = Method::Get,
    .title  = "NOTES",
    .nav    = "the notes it is holding",
    .note   = kNotesNote,
    .css    = kNotesCss,
    .fn     = notesPage,
};

/// The add and delete actions sit under /notes. They take no title, so
/// neither appears in the footer.
constexpr PageInfo kAddPage{
    .path   = "/notes/add",
    .method = Method::Post,
    .title  = nullptr,
    .nav    = nullptr,
    .note   = nullptr,
    .css    = nullptr,
    .fn     = addPage,
};

constexpr PageInfo kDeletePage{
    .path   = "/notes/del",
    .method = Method::Post,
    .title  = nullptr,
    .nav    = nullptr,
    .note   = nullptr,
    .css    = nullptr,
    .fn     = deletePage,
};

SD_REGISTER_PAGE(NotesPage, kNotesPage)
SD_REGISTER_PAGE(AddPage, kAddPage)
SD_REGISTER_PAGE(DeletePage, kDeletePage)

}  // namespace
}  // namespace sd
