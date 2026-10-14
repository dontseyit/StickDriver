#pragma once
// -----------------------------------------------------------------------------
//  PageRegistry: the set of pages the web console serves, populated at
//  static-init time by SD_REGISTER_PAGE.
//
//  Pages register themselves the same way apps do. To add a page, write one
//  translation unit that ends in SD_REGISTER_PAGE; to remove it, delete the
//  file. Routes, footer links and the front page's buttons all come from the
//  registry, so no other file changes.
//
//  Keep Arduino out of this header. Route matching, duplicate checks and footer
//  links are list logic, and test/test_web runs them on the host. Put code that
//  needs a socket in web/Console.h. For the same reason Method is a local enum
//  in place of HTTPMethod, and Page is only forward-declared.
// -----------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

namespace sd {

class Page;

/// The HTTP method a page answers. It is defined here so this header compiles
/// without Arduino.
enum class Method : uint8_t { Get, Post };

/// The function that answers a page's requests. It receives the request and
/// decides whether to open a document; see Page in web/Console.h.
using PageFn = void (*)(Page&);

struct PageInfo {
    /// The path, starting with '/'. Two pages may share a path only if their
    /// methods differ. A form uses this to post back to its own page.
    const char* path = nullptr;
    Method      method = Method::Get;

    /// The fixed document title shown in the browser tab. The page writes its
    /// own <h1>, and that heading may differ.
    const char* title = nullptr;

    /// The link text for this page in other pages' footers and on the front
    /// page. Leave it null for a page reached only from another page, such as a
    /// picture or a CSV.
    const char* nav = nullptr;

    /// HTML that the frame writes unchanged between the body and the footer
    /// links, or null for none.
    const char* note = nullptr;

    /// CSS rules only this page needs, or null. The frame writes them into its
    /// own <style> block after the shared rules.
    ///
    /// Put a rule that two pages use in kStyle in web/Console.cpp.
    const char* css = nullptr;

    PageFn fn = nullptr;
};

/// Constructing one of these at namespace scope adds the page to the registry.
struct PageRegistrar {
    explicit PageRegistrar(const PageInfo& info);
};

class PageRegistry {
public:
    static constexpr size_t kMaxPages = 24;

    static PageRegistry& instance();

    /// Refuses a page with no path, no function or no leading '/' in its path.
    /// Also refuses a second page with the same path and method, and any page
    /// past kMaxPages. Returns false for a refused page and leaves the registry
    /// unchanged.
    bool add(const PageInfo& info);

    size_t          count() const { return _count; }
    const PageInfo& at(size_t i) const { return *_pages[i]; }

    /// The page for a path and method, or null. A GET and a POST on one path
    /// are different pages.
    const PageInfo* find(const char* path, Method m) const;

    /// Write to `out` every registered page with a nav label, except pages at
    /// `path`. Returns how many it wrote, at most `max`.
    int navFor(const char* path, const PageInfo** out, int max) const;

    /// Empty the registry. Only tests call this, so each test starts empty.
    void clear() { _count = 0; }

private:
    PageRegistry() = default;

    const PageInfo* _pages[kMaxPages]{};
    size_t          _count = 0;
};

/// Place at the bottom of a page's .cpp, next to its `kPage`.
#define SD_REGISTER_PAGE(Name, INFO) \
    static const ::sd::PageRegistrar Name##_registrar{(INFO)};

}  // namespace sd
