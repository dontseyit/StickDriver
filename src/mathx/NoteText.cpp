#include "mathx/NoteText.h"

#include "mathx/NoteChars.h"

#include <cstring>

namespace sd {

namespace {

bool isBlank(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

/// Returns the sequence length in bytes that UTF-8 lead byte `lead` claims.
/// The caller handles truncated or malformed sequences and always advances at
/// least one byte, so a bad lead cannot stall the walk.
int utf8Len(unsigned char lead) {
    if (lead < 0x80) return 1;
    if ((lead & 0xE0) == 0xC0) return 2;
    if ((lead & 0xF0) == 0xE0) return 3;
    if ((lead & 0xF8) == 0xF0) return 4;
    return 1;  // a stray continuation byte
}

/// Returns the codepoint that `n` bytes at `p` encode, or 0 for a sequence it
/// rejects. `formed` tells the caller how far to step past a rejected one.
///
///   Broken (`formed` false). A promised continuation byte is not one, so only
///   the lead byte belongs to the sequence.
///
///   Overlong (`formed` true). Every byte is in place, but the character has a
///   shorter encoding. The sequence IS n bytes and all of them are consumed.
///   Accepting two spellings of one character lets it bypass a filter.
uint32_t utf8Decode(const char* p, int n, bool& formed) {
    formed = true;
    const unsigned char c0 = static_cast<unsigned char>(p[0]);
    if (n == 1) return c0 < 0x80 ? c0 : 0;

    uint32_t cp = c0 & (0x7Fu >> n);
    for (int i = 1; i < n; ++i) {
        const unsigned char ci = static_cast<unsigned char>(p[i]);
        if ((ci & 0xC0) != 0x80) { formed = false; return 0; }
        cp = (cp << 6) | (ci & 0x3Fu);
    }
    static const uint32_t kFloor[5] = {0, 0, 0x80, 0x800, 0x10000};
    return (cp >= kFloor[n]) ? cp : 0;
}

/// Returns true when the panel font has a glyph for non-ASCII `cp`. The list
/// comes from the table that builds the font (see mathx/NoteChars.h).
bool drawable(uint32_t cp) {
    for (int i = 0; i < kNoteExtraCount; ++i) {
        if (kNoteExtraCp[i] == cp) return true;
        if (kNoteExtraCp[i] > cp) break;   // sorted
    }
    return false;
}

/// Returns the entity for `c`, or nullptr when `c` needs no escape.
const char* entityFor(char c) {
    switch (c) {
        case '&':  return "&amp;";
        case '<':  return "&lt;";
        case '>':  return "&gt;";
        case '"':  return "&quot;";
        // Use the numeric form. HTML 4 does not define &apos;, so a reader
        // older than HTML5 would show it as literal text.
        case '\'': return "&#39;";
        default:   return nullptr;
    }
}

}  // namespace

// -----------------------------------------------------------------------------
size_t noteSanitise(char* text, size_t len) {
    if (!text) return 0;

    size_t w = 0;
    for (size_t r = 0; r < len;) {
        const unsigned char c = static_cast<unsigned char>(text[r]);

        if (c == '\r') {
            // A CR or a CRLF becomes one LF. Skip the LF of a CRLF here, or it
            // becomes a second newline.
            text[w++] = '\n';
            ++r;
            if (r < len && text[r] == '\n') ++r;
            continue;
        }
        if (c == '\n') { text[w++] = '\n'; ++r; continue; }
        if (c == '\t') { text[w++] = ' ';  ++r; continue; }
        if (c < 0x20 || c == 0x7F) { ++r; continue; }   // other controls
        if (c < 0x80) { text[w++] = static_cast<char>(c); ++r; continue; }

        // The length the lead byte claims, clamped to the bytes remaining.
        size_t step = static_cast<size_t>(utf8Len(c));
        if (step > len - r) step = len - r;

        bool           formed = true;
        const uint32_t cp =
            (step > 1) ? utf8Decode(text + r, static_cast<int>(step), formed) : 0;

        if (cp && drawable(cp)) {
            // Keep the bytes as typed, so the phone and the panel show the same
            // word.
            for (size_t i = 0; i < step; ++i) text[w++] = text[r + i];
            r += step;
            continue;
        }

        // Write one placeholder for the whole SEQUENCE. A three-byte glyph is
        // one typed character.
        //
        // A broken sequence consumes only its lead byte. Consuming the bytes it
        // promised would drop the next character, which was never part of it.
        text[w++] = kNoteUnprintable;
        r += formed ? step : 1;
    }

    // This second pass removes trailing spaces on each line, then trailing
    // blank lines. The first pass cannot tell that a space is trailing until it
    // reads what follows.
    size_t out = 0;
    for (size_t i = 0; i < w; ++i) {
        if (text[i] == '\n') {
            while (out > 0 && text[out - 1] == ' ') --out;
        }
        text[out++] = text[i];
    }
    while (out > 0 && isBlank(text[out - 1])) --out;

    // Remove leading blank lines too.
    size_t lead = 0;
    while (lead < out && isBlank(text[lead])) ++lead;
    if (lead) {
        out -= lead;
        std::memmove(text, text + lead, out);
    }

    text[out] = '\0';
    return out;
}

bool noteHasContent(const char* text) {
    if (!text) return false;
    for (const char* p = text; *p; ++p) {
        if (!isBlank(*p)) return true;
    }
    return false;
}

// -----------------------------------------------------------------------------
void noteTitle(const char* body, char* out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!body) { std::strncpy(out, "(blank)", cap - 1); out[cap - 1] = '\0'; return; }

    // Skip leading blank lines. The title is the first non-blank line.
    const char* p = body;
    while (*p && isBlank(*p)) ++p;
    if (!*p) { std::strncpy(out, "(blank)", cap - 1); out[cap - 1] = '\0'; return; }

    const char* end = p;
    while (*end && *end != '\n') ++end;
    while (end > p && isBlank(end[-1])) --end;

    size_t     want = static_cast<size_t>(end - p);
    const bool cut  = (want > kNoteTitleLen) || (want > cap - 1);
    if (want > kNoteTitleLen) want = kNoteTitleLen;
    if (want > cap - 1) want = cap - 1;

    // Reserve room for the ellipsis BEFORE the boundary check. Overwriting the
    // last three bytes afterwards can split a UTF-8 sequence and leave an
    // orphaned lead byte.
    size_t take = want;
    if (cut && take >= 4) take -= 3;

    // Step back to a character boundary. A cut between the two bytes of a
    // g-breve leaves a byte that is not a letter.
    while (take > 0 && (static_cast<unsigned char>(p[take]) & 0xC0) == 0x80) --take;

    std::memcpy(out, p, take);
    out[take] = '\0';

    // `cut` means only that the TITLE was cut. The row's preview shows whether
    // the note has more lines.
    if (cut && take > 0 && take + 3 <= cap - 1) std::memcpy(out + take, "...", 4);
}

// -----------------------------------------------------------------------------
namespace {
/// Names are zero-padded to this width, so they sort in id order. The fixed
/// width lets noteIdFromName() parse by position.
constexpr int kNameDigits = 8;
}  // namespace

void noteNameFor(uint32_t id, char* out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (cap < static_cast<size_t>(kNameDigits) + 5) return;

    for (int i = kNameDigits - 1; i >= 0; --i) {
        out[i] = static_cast<char>('0' + (id % 10u));
        id /= 10u;
    }
    std::memcpy(out + kNameDigits, ".txt", 5);
}

bool noteIdFromName(const char* name, uint32_t& id) {
    if (!name) return false;
    const char* slash = std::strrchr(name, '/');
    const char* base  = slash ? slash + 1 : name;

    uint32_t v = 0;
    for (int i = 0; i < kNameDigits; ++i) {
        if (base[i] < '0' || base[i] > '9') return false;
        v = v * 10u + static_cast<uint32_t>(base[i] - '0');
    }
    if (std::strcmp(base + kNameDigits, ".txt") != 0) return false;
    // Ids start at 1, so reject 00000000.txt.
    if (v == 0) return false;

    id = v;
    return true;
}

// -----------------------------------------------------------------------------
size_t htmlEscapedLen(const char* in) {
    if (!in) return 0;
    size_t n = 0;
    for (const char* p = in; *p; ++p) {
        const char* e = entityFor(*p);
        n += e ? std::strlen(e) : 1;
    }
    return n;
}

size_t htmlEscape(const char* in, char* out, size_t cap, const char** stoppedAt) {
    if (stoppedAt) *stoppedAt = in;
    if (!out || cap == 0) return 0;
    if (!in) { out[0] = '\0'; return 0; }

    size_t      w = 0;
    const char* p = in;
    for (; *p; ++p) {
        const char*  e    = entityFor(*p);
        const size_t need = e ? std::strlen(e) : 1;
        // Write whole entities only. A partial entity such as `&am` shows as
        // wrong text.
        if (w + need + 1 > cap) break;
        if (e) {
            std::memcpy(out + w, e, need);
        } else {
            out[w] = *p;
        }
        w += need;
    }
    out[w] = '\0';
    if (stoppedAt) *stoppedAt = p;
    return w;
}

}  // namespace sd
