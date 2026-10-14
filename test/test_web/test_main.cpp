// -----------------------------------------------------------------------------
//  Host tests for the web console's page registry.  pio test -e native
//
//  PageRegistry picks the page that answers a request, refuses a second page
//  on one route and lists the pages for a footer. The tests run without a
//  socket.
// -----------------------------------------------------------------------------
#include <unity.h>

#include <cstdio>

#include "web/PageRegistry.h"

using namespace sd;

namespace {

/// A page body the tests never run. The header under test only
/// forward-declares Page.
void nothing(Page&) {}

PageInfo page(const char* path, Method m = Method::Get, const char* nav = nullptr) {
    PageInfo p;
    p.path   = path;
    p.method = m;
    p.title  = "T";
    p.nav    = nav;
    p.fn     = nothing;
    return p;
}

PageRegistry& fresh() {
    PageRegistry& r = PageRegistry::instance();
    r.clear();
    return r;
}

}  // namespace

// -----------------------------------------------------------------------------
//  Taking a page
// -----------------------------------------------------------------------------
void test_a_registered_page_can_be_found_again(void) {
    PageRegistry&  r = fresh();
    const PageInfo p = page("/rides");
    TEST_ASSERT_TRUE(r.add(p));
    TEST_ASSERT_EQUAL_UINT32(1u, r.count());
    TEST_ASSERT_EQUAL_PTR(&p, r.find("/rides", Method::Get));
}

void test_a_path_nobody_registered_is_not_found(void) {
    PageRegistry&  r = fresh();
    const PageInfo p = page("/rides");
    r.add(p);
    TEST_ASSERT_NULL(r.find("/places", Method::Get));
    TEST_ASSERT_NULL(r.find(nullptr, Method::Get));
}

void test_the_method_is_part_of_the_question(void) {
    // The /add form posts to /, the path the main page serves. The lookup keeps
    // GET / and POST / apart.
    PageRegistry&  r    = fresh();
    const PageInfo get  = page("/", Method::Get);
    const PageInfo post = page("/", Method::Post);
    TEST_ASSERT_TRUE(r.add(get));
    TEST_ASSERT_TRUE(r.add(post));
    TEST_ASSERT_EQUAL_PTR(&get, r.find("/", Method::Get));
    TEST_ASSERT_EQUAL_PTR(&post, r.find("/", Method::Post));
}

void test_one_route_cannot_be_claimed_twice(void) {
    // add() refuses the second page and keeps the first.
    PageRegistry&  r     = fresh();
    const PageInfo first = page("/rides");
    const PageInfo again = page("/rides");
    TEST_ASSERT_TRUE(r.add(first));
    TEST_ASSERT_FALSE(r.add(again));
    TEST_ASSERT_EQUAL_UINT32(1u, r.count());
    TEST_ASSERT_EQUAL_PTR(&first, r.find("/rides", Method::Get));
}

void test_a_path_under_another_page_is_its_own_page(void) {
    // A feature's pages share its path prefix (/notes, /notes/add, /notes/del).
    // A lookup matches the whole path.
    PageRegistry&  r    = fresh();
    const PageInfo list = page("/notes", Method::Get, "notes");
    const PageInfo add  = page("/notes/add", Method::Post);
    TEST_ASSERT_TRUE(r.add(list));
    TEST_ASSERT_TRUE(r.add(add));

    TEST_ASSERT_EQUAL_PTR(&list, r.find("/notes", Method::Get));
    TEST_ASSERT_EQUAL_PTR(&add, r.find("/notes/add", Method::Post));
    TEST_ASSERT_NULL(r.find("/notes/add", Method::Get));
    TEST_ASSERT_NULL(r.find("/notes/", Method::Get));
}

void test_a_page_that_could_never_answer_is_refused(void) {
    PageRegistry& r = fresh();

    PageInfo noPath = page("/x");
    noPath.path     = nullptr;
    TEST_ASSERT_FALSE(r.add(noPath));

    PageInfo noFn = page("/x");
    noFn.fn       = nullptr;
    TEST_ASSERT_FALSE(r.add(noFn));

    // Every request path starts with a slash, so a path without one never
    // matches.
    const PageInfo noSlash = page("rides");
    TEST_ASSERT_FALSE(r.add(noSlash));

    TEST_ASSERT_EQUAL_UINT32(0u, r.count());
}

void test_the_registry_stops_rather_than_overruns(void) {
    PageRegistry& r = fresh();
    PageInfo      held[PageRegistry::kMaxPages + 2];
    char          paths[PageRegistry::kMaxPages + 2][8];

    for (size_t i = 0; i < PageRegistry::kMaxPages + 2; ++i) {
        std::snprintf(paths[i], sizeof(paths[i]), "/p%u", static_cast<unsigned>(i));
        held[i] = page(paths[i]);
        const bool ok = r.add(held[i]);
        TEST_ASSERT_EQUAL(i < PageRegistry::kMaxPages, ok);
    }
    TEST_ASSERT_EQUAL_UINT32(PageRegistry::kMaxPages, r.count());
}

// -----------------------------------------------------------------------------
//  What belongs in a footer
// -----------------------------------------------------------------------------
void test_a_page_does_not_link_to_itself(void) {
    PageRegistry&  r = fresh();
    const PageInfo a = page("/", Method::Get, "notes");
    const PageInfo b = page("/rides", Method::Get, "rides");
    r.add(a);
    r.add(b);

    const PageInfo* nav[4];
    TEST_ASSERT_EQUAL_INT(1, r.navFor("/rides", nav, 4));
    TEST_ASSERT_EQUAL_PTR(&a, nav[0]);
}

void test_a_page_with_no_label_is_not_somewhere_to_go(void) {
    // The footer lists only pages with a nav label. The PNG and CSV have none.
    PageRegistry&  r   = fresh();
    const PageInfo png = page("/ride.png");
    const PageInfo csv = page("/ride.csv");
    const PageInfo pg  = page("/rides", Method::Get, "rides");
    r.add(png);
    r.add(csv);
    r.add(pg);

    const PageInfo* nav[4];
    TEST_ASSERT_EQUAL_INT(1, r.navFor("/", nav, 4));
    TEST_ASSERT_EQUAL_PTR(&pg, nav[0]);
}

void test_a_form_does_not_put_the_page_it_returns_to_in_its_own_footer(void) {
    // POST / and GET / share one path. navFor() excludes by path, so the form at
    // / leaves GET / out of its footer.
    PageRegistry&  r    = fresh();
    const PageInfo get  = page("/", Method::Get, "notes");
    const PageInfo post = page("/", Method::Post);
    r.add(get);
    r.add(post);

    const PageInfo* nav[4];
    TEST_ASSERT_EQUAL_INT(0, r.navFor("/", nav, 4));
}

void test_a_footer_never_writes_past_what_it_was_given(void) {
    PageRegistry& r = fresh();
    PageInfo      held[5];
    char          paths[5][8];
    for (int i = 0; i < 5; ++i) {
        std::snprintf(paths[i], sizeof(paths[i]), "/p%d", i);
        held[i] = page(paths[i], Method::Get, "somewhere");
        r.add(held[i]);
    }

    const PageInfo* nav[2];
    TEST_ASSERT_EQUAL_INT(2, r.navFor("/p0", nav, 2));
    TEST_ASSERT_EQUAL_INT(0, r.navFor("/p0", nav, 0));
}

void test_an_empty_console_has_nowhere_to_go(void) {
    PageRegistry&   r = fresh();
    const PageInfo* nav[4];
    TEST_ASSERT_EQUAL_INT(0, r.navFor("/", nav, 4));
    TEST_ASSERT_EQUAL_UINT32(0u, r.count());
}

// -----------------------------------------------------------------------------
int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_a_registered_page_can_be_found_again);
    RUN_TEST(test_a_path_nobody_registered_is_not_found);
    RUN_TEST(test_the_method_is_part_of_the_question);
    RUN_TEST(test_one_route_cannot_be_claimed_twice);
    RUN_TEST(test_a_path_under_another_page_is_its_own_page);
    RUN_TEST(test_a_page_that_could_never_answer_is_refused);
    RUN_TEST(test_the_registry_stops_rather_than_overruns);

    RUN_TEST(test_a_page_does_not_link_to_itself);
    RUN_TEST(test_a_page_with_no_label_is_not_somewhere_to_go);
    RUN_TEST(test_a_form_does_not_put_the_page_it_returns_to_in_its_own_footer);
    RUN_TEST(test_a_footer_never_writes_past_what_it_was_given);
    RUN_TEST(test_an_empty_console_has_nowhere_to_go);

    return UNITY_END();
}
