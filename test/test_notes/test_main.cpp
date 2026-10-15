// -----------------------------------------------------------------------------
//  Host tests for note text handling.  pio test -e native
//
//  A browser renders any text, and the panel has a 96-glyph bitmap font. These
//  tests cover the normalisation that makes both show the same note. They also
//  cover the escape that keeps a note such as "temp < 5" from breaking its page.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cstring>
#include <initializer_list>
#include <string>

#include "mathx/NoteText.h"

using namespace sd;

namespace {

/// Sanitises a copy, so the literals in the tests stay readable.
std::string clean(const std::string& in) {
    char buf[512];
    std::memcpy(buf, in.data(), in.size());
    buf[in.size()] = '\0';
    const size_t n = noteSanitise(buf, in.size());
    TEST_ASSERT_EQUAL_size_t(n, std::strlen(buf));
    return std::string(buf, n);
}

std::string titleOf(const char* body, size_t cap = 64) {
    char buf[128];
    noteTitle(body, buf, cap);
    return std::string(buf);
}

std::string escaped(const char* in, size_t cap = 256) {
    char buf[512];
    const size_t n = htmlEscape(in, buf, cap);
    TEST_ASSERT_EQUAL_size_t(n, std::strlen(buf));
    return std::string(buf);
}

}  // namespace

// -----------------------------------------------------------------------------
//  Normalising what a browser sent
// -----------------------------------------------------------------------------
void test_line_endings_become_one_kind(void) {
    // A browser sends what its platform uses. Three of them arrive here.
    TEST_ASSERT_EQUAL_STRING("a\nb", clean("a\r\nb").c_str());
    TEST_ASSERT_EQUAL_STRING("a\nb", clean("a\rb").c_str());
    TEST_ASSERT_EQUAL_STRING("a\nb", clean("a\nb").c_str());
}

void test_a_crlf_is_one_newline_and_not_two(void) {
    // The CR emits the newline and the LF is skipped, so a Windows note keeps
    // single spacing.
    TEST_ASSERT_EQUAL_STRING("a\nb\nc", clean("a\r\nb\r\nc").c_str());
}

void test_tabs_become_spaces_and_other_controls_go(void) {
    TEST_ASSERT_EQUAL_STRING("a b", clean("a\tb").c_str());
    TEST_ASSERT_EQUAL_STRING("ab", clean("a\x01\x1F\x7F" "b").c_str());
}

void test_one_placeholder_for_a_whole_utf8_character(void) {
    // One ? per character. A three-byte glyph is one typed character, and
    // "???" would overstate the loss.
    TEST_ASSERT_EQUAL_STRING("?", clean("\xE2\x82\xAC").c_str());          // euro
    TEST_ASSERT_EQUAL_STRING("a?b", clean("a\xC3\xA9" "b").c_str());       // e-acute
    TEST_ASSERT_EQUAL_STRING("?", clean("\xF0\x9F\x98\x80").c_str());      // emoji
    TEST_ASSERT_EQUAL_STRING("??", clean("\xC3\xA9\xC3\xA9").c_str());
}

void test_turkish_survives_because_the_panel_can_draw_it(void) {
    // A note typed in Turkish is stored in Turkish, so the phone and the panel
    // show the same word.
    // The literals use \\u escapes. A hex escape such as "\\xC3\\xA7ek" would
    // swallow the 'e', because 'e' is a hex digit.
    for (const char* w : {"\u00e7i\u00e7ek", "ya\u011fmur", "\u015feker",
                          "\u0131s\u0131nma", "\u0130stanbul",
                          "\u00d6\u00fc\u00c7\u015e\u011e"}) {
        TEST_ASSERT_EQUAL_STRING_MESSAGE(w, clean(w).c_str(), w);
    }
}

void test_the_two_i_letters_stay_different(void) {
    // Turkish distinguishes the dotted and dotless i, and so does the store.
    // Some words change meaning when one replaces the other.
    const std::string dotless = clean("\u0131");
    const std::string dotted  = clean("i");
    TEST_ASSERT_TRUE(dotless != dotted);
    TEST_ASSERT_EQUAL_STRING("\u0131", dotless.c_str());
}

void test_a_malformed_sequence_is_one_placeholder_not_a_letter(void) {
    // A two-byte lead byte followed by a byte that is not a continuation. The
    // panel cannot decode it either, so the sanitiser replaces it.
    TEST_ASSERT_EQUAL_STRING("?a", clean("\xC3" "a").c_str());   // lead, then 'a'
    // An overlong encoding of 'A'. It spells a character that already has a
    // shorter form.
    TEST_ASSERT_EQUAL_STRING("?", clean("\xC1\x81").c_str());
}

void test_a_truncated_sequence_cannot_run_past_the_end(void) {
    // A lead byte claims four bytes and only two are present. The walk must
    // advance and stop inside the buffer.
    TEST_ASSERT_EQUAL_STRING("?", clean("\xF0\x9F").c_str());
    TEST_ASSERT_EQUAL_STRING("?", clean("\x80").c_str());  // stray continuation
}

void test_trailing_space_and_blank_lines_go(void) {
    TEST_ASSERT_EQUAL_STRING("a\nb", clean("a   \nb   ").c_str());
    TEST_ASSERT_EQUAL_STRING("a", clean("a\n\n\n").c_str());
}

void test_leading_blank_lines_go_too(void) {
    // A textarea adds these by itself. A blank first line would take a quarter
    // of the panel.
    TEST_ASSERT_EQUAL_STRING("a", clean("\n\n  a").c_str());
}

void test_sanitising_twice_changes_nothing(void) {
    const std::string once = clean("  \r\n hello \t world \r\n\r\n");
    TEST_ASSERT_EQUAL_STRING(once.c_str(), clean(once).c_str());
}

void test_an_empty_note_survives_being_cleaned(void) {
    TEST_ASSERT_EQUAL_STRING("", clean("").c_str());
    TEST_ASSERT_EQUAL_STRING("", clean("   \r\n\t  ").c_str());
    TEST_ASSERT_FALSE(noteHasContent(""));
    TEST_ASSERT_FALSE(noteHasContent("  \n\t "));
    TEST_ASSERT_TRUE(noteHasContent(" x "));
}

// -----------------------------------------------------------------------------
//  Titles
// -----------------------------------------------------------------------------
void test_the_title_is_the_first_line(void) {
    TEST_ASSERT_EQUAL_STRING("shopping", titleOf("shopping\nmilk\neggs").c_str());
}

void test_a_second_line_does_not_earn_an_ellipsis(void) {
    // The ellipsis marks a cut title only. A note with more lines keeps a
    // plain title, so its heading does not look truncated.
    TEST_ASSERT_EQUAL_STRING("milk", titleOf("milk\neggs").c_str());
}

void test_a_title_is_never_cut_mid_character(void) {
    // The cut keeps the whole g-breve or drops it. Half of it would draw as a
    // broken glyph.
    std::string body;
    for (int i = 0; i < 40; ++i) body += "\u011f";   // 40 two-byte letters
    const std::string t = titleOf(body.c_str());

    // Walk the title and check that every lead byte has its continuation. A
    // count of pairs misses this after the ellipsis adds three ASCII bytes.
    size_t i = 0;
    while (i < t.size()) {
        const unsigned char c = static_cast<unsigned char>(t[i]);
        size_t              n = 1;
        if ((c & 0xE0) == 0xC0) n = 2;
        else if ((c & 0xF0) == 0xE0) n = 3;
        else if ((c & 0xF8) == 0xF0) n = 4;
        TEST_ASSERT_TRUE_MESSAGE(i + n <= t.size(), "a lead byte lost its tail");
        for (size_t k = 1; k < n; ++k) {
            TEST_ASSERT_EQUAL_HEX8(0x80, static_cast<unsigned char>(t[i + k]) & 0xC0);
        }
        i += n;
    }
    TEST_ASSERT_TRUE(t.size() <= kNoteTitleLen);
}

void test_a_long_first_line_is_cut_inside_its_budget(void) {
    const std::string t = titleOf(
        "this first line is considerably longer than the column it has to fit");
    TEST_ASSERT_TRUE(t.size() <= kNoteTitleLen);
    TEST_ASSERT_EQUAL_STRING("...", t.substr(t.size() - 3).c_str());
}

void test_a_small_buffer_is_respected_over_the_budget(void) {
    char buf[8];
    noteTitle("something far too long for this", buf, sizeof(buf));
    TEST_ASSERT_TRUE(std::strlen(buf) < sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("...", buf + std::strlen(buf) - 3);
}

void test_a_title_skips_the_blank_lines_above_it(void) {
    TEST_ASSERT_EQUAL_STRING("real", titleOf("\n\n   real\nmore").c_str());
}

void test_a_blank_note_is_named_rather_than_left_empty(void) {
    // An empty list row looks like a fault, so the title is never empty.
    TEST_ASSERT_EQUAL_STRING("(blank)", titleOf("").c_str());
    TEST_ASSERT_EQUAL_STRING("(blank)", titleOf("   \n  ").c_str());
    TEST_ASSERT_EQUAL_STRING("(blank)", titleOf(nullptr).c_str());
}

// -----------------------------------------------------------------------------
//  Filenames, which are the index
// -----------------------------------------------------------------------------
void test_a_name_round_trips_through_its_id(void) {
    // The directory is the index and the filename is the id. A formatter and a
    // parser that disagree lose notes.
    for (uint32_t id : {1u, 7u, 42u, 1000u, 99999999u}) {
        char name[16];
        noteNameFor(id, name, sizeof(name));
        uint32_t back = 0;
        TEST_ASSERT_TRUE_MESSAGE(noteIdFromName(name, back), name);
        TEST_ASSERT_EQUAL_UINT32(id, back);
    }
}

void test_a_name_is_padded_to_a_fixed_width(void) {
    char name[16];
    noteNameFor(7, name, sizeof(name));
    TEST_ASSERT_EQUAL_STRING("00000007.txt", name);
}

void test_a_path_parses_as_well_as_a_bare_name(void) {
    // Some cores hand back a basename from File::name() and some a full path.
    uint32_t id = 0;
    TEST_ASSERT_TRUE(noteIdFromName("/notes/00000007.txt", id));
    TEST_ASSERT_EQUAL_UINT32(7, id);
}

void test_somebody_elses_file_is_not_taken_for_a_note(void) {
    // sscanf("%8lu.txt") returns 1 for each of these, because a trailing
    // literal that fails to match leaves the count unchanged. The parser
    // rejects them, so a stray file never moves the next id.
    uint32_t id = 99;
    for (const char* bad : {"7.bak", "00000007.dat", "0000007.txt",
                            "000000007.txt", "0000000a.txt", "00000000.txt",
                            "readme", "", ".txt"}) {
        TEST_ASSERT_FALSE_MESSAGE(noteIdFromName(bad, id), bad);
    }
    TEST_ASSERT_EQUAL_UINT32(99, id);   // and it left the caller's value alone
}

void test_a_buffer_too_small_for_a_name_gets_none(void) {
    char name[8] = {'x'};
    noteNameFor(7, name, sizeof(name));
    TEST_ASSERT_EQUAL_STRING("", name);
}

// -----------------------------------------------------------------------------
//  Escaping
// -----------------------------------------------------------------------------
void test_the_five_that_matter_are_escaped(void) {
    TEST_ASSERT_EQUAL_STRING("&amp;&lt;&gt;&quot;&#39;", escaped("&<>\"'").c_str());
}

void test_an_ordinary_note_passes_through_untouched(void) {
    TEST_ASSERT_EQUAL_STRING("milk, eggs (2)", escaped("milk, eggs (2)").c_str());
}

void test_a_note_about_a_comparison_does_not_eat_the_page(void) {
    // The common case.
    TEST_ASSERT_EQUAL_STRING("temp &lt; 5 &amp;&amp; rising",
                             escaped("temp < 5 && rising").c_str());
}

void test_escaping_never_writes_half_an_entity(void) {
    // A cut entity such as `&am` is a different character sequence. A
    // five-byte entity and its terminator need six bytes, and five fail.
    char buf[8];
    TEST_ASSERT_EQUAL_size_t(5, htmlEscape("&", buf, 6));
    TEST_ASSERT_EQUAL_STRING("&amp;", buf);

    TEST_ASSERT_EQUAL_size_t(0, htmlEscape("&", buf, 5));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_escaping_stops_cleanly_part_way_through(void) {
    char buf[16];
    const size_t n = htmlEscape("ab&cd", buf, 8);
    TEST_ASSERT_EQUAL_STRING("ab&amp;", buf);
    TEST_ASSERT_EQUAL_size_t(7, n);
}

void test_a_one_byte_buffer_gets_only_a_terminator(void) {
    char buf[4] = {'x', 'x', 'x', 'x'};
    TEST_ASSERT_EQUAL_size_t(0, htmlEscape("hello", buf, 1));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_a_long_note_escapes_in_chunks(void) {
    // The page streams a 2 KB note through a 32-byte buffer, so a request
    // needs no note-sized buffer. The chunks must equal the one-shot escape.
    std::string body;
    for (int i = 0; i < 200; ++i) body += "a<b&c'd ";

    std::string joined;
    const char* p = body.c_str();
    while (*p) {
        char        chunk[32];
        const char* next = nullptr;
        htmlEscape(p, chunk, sizeof(chunk), &next);
        TEST_ASSERT_TRUE_MESSAGE(next > p, "a chunk that consumed nothing spins");
        joined += chunk;
        p = next;
    }

    char whole[8192];
    htmlEscape(body.c_str(), whole, sizeof(whole));
    TEST_ASSERT_EQUAL_STRING(whole, joined.c_str());
}

void test_where_it_stopped_is_reported_even_when_it_wrote_nothing(void) {
    // With no room for the first entity, the escape reports no progress. The
    // loop guard depends on it.
    const char* in = "&x";
    char        buf[8];
    const char* at = nullptr;
    TEST_ASSERT_EQUAL_size_t(0, htmlEscape(in, buf, 5, &at));
    TEST_ASSERT_EQUAL_PTR(in, at);
}

void test_the_predicted_length_is_the_written_length(void) {
    // Callers size buffers from this length. If the two disagree, the escape
    // truncates every note that contains an apostrophe.
    for (const char* s : {"", "plain", "&<>\"'", "a&b<c", "'''''"}) {
        const size_t want = htmlEscapedLen(s);
        char         buf[128];
        TEST_ASSERT_EQUAL_size_t(want, htmlEscape(s, buf, sizeof(buf)));
    }
}

// -----------------------------------------------------------------------------
void setUp() {}
void tearDown() {}

int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_line_endings_become_one_kind);
    RUN_TEST(test_a_crlf_is_one_newline_and_not_two);
    RUN_TEST(test_tabs_become_spaces_and_other_controls_go);
    RUN_TEST(test_one_placeholder_for_a_whole_utf8_character);
    RUN_TEST(test_a_truncated_sequence_cannot_run_past_the_end);
    RUN_TEST(test_turkish_survives_because_the_panel_can_draw_it);
    RUN_TEST(test_the_two_i_letters_stay_different);
    RUN_TEST(test_a_malformed_sequence_is_one_placeholder_not_a_letter);
    RUN_TEST(test_trailing_space_and_blank_lines_go);
    RUN_TEST(test_leading_blank_lines_go_too);
    RUN_TEST(test_sanitising_twice_changes_nothing);
    RUN_TEST(test_an_empty_note_survives_being_cleaned);

    RUN_TEST(test_the_title_is_the_first_line);
    RUN_TEST(test_a_second_line_does_not_earn_an_ellipsis);
    RUN_TEST(test_a_title_is_never_cut_mid_character);
    RUN_TEST(test_a_long_first_line_is_cut_inside_its_budget);
    RUN_TEST(test_a_small_buffer_is_respected_over_the_budget);
    RUN_TEST(test_a_title_skips_the_blank_lines_above_it);
    RUN_TEST(test_a_blank_note_is_named_rather_than_left_empty);

    RUN_TEST(test_a_name_round_trips_through_its_id);
    RUN_TEST(test_a_name_is_padded_to_a_fixed_width);
    RUN_TEST(test_a_path_parses_as_well_as_a_bare_name);
    RUN_TEST(test_somebody_elses_file_is_not_taken_for_a_note);
    RUN_TEST(test_a_buffer_too_small_for_a_name_gets_none);

    RUN_TEST(test_the_five_that_matter_are_escaped);
    RUN_TEST(test_an_ordinary_note_passes_through_untouched);
    RUN_TEST(test_a_note_about_a_comparison_does_not_eat_the_page);
    RUN_TEST(test_escaping_never_writes_half_an_entity);
    RUN_TEST(test_escaping_stops_cleanly_part_way_through);
    RUN_TEST(test_a_one_byte_buffer_gets_only_a_terminator);
    RUN_TEST(test_a_long_note_escapes_in_chunks);
    RUN_TEST(test_where_it_stopped_is_reported_even_when_it_wrote_nothing);
    RUN_TEST(test_the_predicted_length_is_the_written_length);

    return UNITY_END();
}
