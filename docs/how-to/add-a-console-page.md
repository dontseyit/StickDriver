# How to add a page to the console

A feature with more to show than the 240×135 panel holds can add a web page
beside its own code. CONSOLE serves the page with no edit.

## 1. Write the page function

```cpp
void notesPage(Page& p) {
    p.open();                       // the document and the shared stylesheet
    p.out().put("<h1>NOTES</h1>");  // the heading is yours, so it can be dynamic
}
```

Write long text with `put()`. `putf()` formats into a 512-byte line and
silently truncates longer output. Pass anything from outside the page through
`escaped()`.

## 2. Register it

```cpp
constexpr PageInfo kNotesPage{
    .path   = "/notes",
    .method = Method::Get,
    .title  = "NOTES",                          // the browser tab
    .nav    = "the notes it is holding",        // its button on the front page
    .note   = kNotesNote,                       // what it says about itself
    .css    = kNotesCss,                        // rules only this page needs
    .fn     = notesPage,
};

SD_REGISTER_PAGE(NotesPage, kNotesPage)
```

## 3. Follow the four rules

1. **Use the feature's own path for everything it owns**, such as `/notes`
   with `/notes/add` and `/notes/del` under it. The root belongs to the base's
   front page, `web/IndexPage.cpp`, and the captive portal redirects every
   request there.
2. **Set `nav` only for a page a person navigates to.** A POST target, a CSV or
   a PNG leaves `nav` null. Link to it from the page above.
3. **Share data through a service, never through the app.** NOTES reads
   `services/NoteStore.h`, and its pages write to it. Only one app runs at a
   time, so a page cannot query the app.
4. **Use `css` for rules only this page needs.** Put a rule that two pages need
   in the shared frame in `web/Console.cpp`.

[`src/apps/notes/NotesPages.cpp`](https://github.com/dontseyit/stickdriver/blob/main/src/apps/notes/NotesPages.cpp)
on `main` is a complete page, with a form and two POST targets.
