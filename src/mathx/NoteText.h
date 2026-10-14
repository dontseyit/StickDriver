#pragma once
// -----------------------------------------------------------------------------
//  NoteText: normalises and escapes note text sent from a phone.
//
//  A note is written in a browser and read on a 240x135 panel with a small
//  bitmap font. The text is normalised ONCE, on arrival, so the phone and the
//  panel show the same text. Normalising on output would let the phone show
//  characters the device cannot.
//
//  Every note goes back out inside an HTML document, so it must be escaped. An
//  unescaped `<`, as in "temp < 5", can turn the rest of the page into markup,
//  including the form used to fix the note. Escaping GROWS the text: one
//  apostrophe becomes five bytes. The writer below stops on whole entities, so
//  a full buffer never ends in a partial one such as `&am`.
//
//  The code makes no hardware calls and is unit-tested on the host.
// -----------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

namespace sd {

/// The longest note kept, in bytes. That is about forty screens at the
/// smallest font, and a whole note fits in RAM.
constexpr size_t kNoteMaxBytes = 2048;

/// How many bytes of the first line the list shows.
///
/// The list draws titles in the 8 px Turkish font from x=10, and
/// 10 + 26*8 = 218 stays clear of the right margin and the scroll bar. List
/// rows do not clip, so a longer title overruns them.
constexpr size_t kNoteTitleLen = 26;

/// Placeholder for a character the panel's font cannot draw. A multi-byte
/// UTF-8 character gets one placeholder, so the count of `?` matches the
/// characters lost.
constexpr char kNoteUnprintable = '?';

/// Normalises `text` in place and returns the new length. Idempotent.
///
/// `text` must have room for one byte past `len` for the terminator. The result
/// is never longer than the input.
///
///  - CRLF and CR become LF.
///  - Tabs become spaces.
///  - Other control characters are dropped.
///  - A non-ASCII character the panel font cannot draw becomes one
///    kNoteUnprintable.
///  - Trailing whitespace on every line is removed, and so are blank lines at
///    either end.
size_t noteSanitise(char* text, size_t len);

/// Returns true when a sanitised note holds anything besides whitespace.
bool noteHasContent(const char* text);

/// Writes the first non-blank line, trimmed and cut to fit, with an ellipsis
/// when cut. Always NUL-terminates. A note with no content gets "(blank)", so
/// its list row is never empty.
void noteTitle(const char* body, char* out, size_t cap);

/// Writes the filename for note `id`, without a directory. The name is eight
/// digits plus ".txt" and needs 13 bytes.
void noteNameFor(uint32_t id, char* out, size_t cap);

/// Parses the id that `name` encodes, from a path or a bare name. Returns false
/// for any name noteNameFor() would not produce.
///
/// Keep the parse strict. `sscanf(base, "%8lu.txt", &id)` returns 1 for
/// "7.bak", because a failed trailing literal does not reduce the ASSIGNMENT
/// count. With sscanf, a foreign file would count as a note, add to the space
/// in use and push the next id past its number.
bool noteIdFromName(const char* name, uint32_t& id);

/// Returns how many bytes htmlEscape() would write, excluding the terminator.
size_t htmlEscapedLen(const char* in);

/// Escapes `in` into `out` for both element text and quoted attributes.
///
/// When `cap` runs out it stops after the last whole entity. It always
/// NUL-terminates and returns the bytes written.
///
/// `stoppedAt`, when given, receives the position reached in the INPUT. Call
/// it in a loop to escape a 2 KB note in chunks through a small buffer. Treat a
/// call with no progress as the end, or the loop never ends when `cap` is too
/// small for one entity.
size_t htmlEscape(const char* in, char* out, size_t cap,
                  const char** stoppedAt = nullptr);

}  // namespace sd
