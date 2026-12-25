#pragma once
// -----------------------------------------------------------------------------
//  Console: the web server and the frame around every registered page.
//
//  Console owns the socket, the captive portal and the frame. The frame is the
//  document, the stylesheet, the footer note and the footer links. A page is a
//  function that writes a body, and it registers through web/PageRegistry.h.
//  Put each page in the directory of the feature it shows.
//
//  A page calls open() to answer with an HTML document. A page that answers
//  with a PNG, a CSV, a 404 or a redirect skips open() and gets no frame.
//  open() writes the head, and the page writes its own <h1>, so a heading such
//  as "NOTE 7" can depend on the request.
//
//  The console names no app. The front page is web/IndexPage.cpp, with the
//  device's raw readings and a button per registered page. It answers at
//  192.168.4.1, where the captive portal redirects every unregistered request,
//  even in a firmware with no apps.
//
//  Page's destructor closes the document, so a page may return at any point.
//  The destructor also sends the final empty chunk. Without that chunk, the
//  phone waits for its own timeout before it shows the page. WebOut flushes
//  from its destructor in the same way.
// -----------------------------------------------------------------------------
#include "web/PageRegistry.h"
#include "web/WebOut.h"

#include <WebServer.h>

#include <cstdint>

namespace sd {

/// The request a page is answering. Use it only inside the page function; it
/// is destroyed when the reply ends.
class Page {
public:
    Page(WebServer& srv, const PageInfo& info) : _srv(srv), _info(info), _out(srv) {}
    ~Page();

    Page(const Page&)            = delete;
    Page& operator=(const Page&) = delete;

    /// Begin an HTML document with the shared head and the registered title.
    void open() { open(_info.title); }
    /// Begin the document with a title chosen after reading the request.
    void open(const char* title);
    bool opened() const { return _opened; }

    /// Write a button for every other registered page that has a nav label. A
    /// page that calls this gets no footer links. The front page uses it, and
    /// other pages keep the links in the footer.
    void links();

    WebOut&    out() { return _out; }
    WebServer& srv() { return _srv; }

    /// The `id` argument, or 0 when it is missing or not positive. Record ids
    /// start at 1, so 0 means no record.
    uint32_t id() const;

    /// Answer a POST with 303 See Other to `path`. A reload then fetches `path`
    /// and does not resend the form.
    void seeOther(const char* path);

private:
    WebServer&      _srv;
    const PageInfo& _info;
    WebOut          _out;
    bool            _opened = false;
    bool            _linked = false;
};

class Console {
public:
    /// Port 80 lets a user type the address with no port number.
    static constexpr uint16_t kPort = 80;

    /// Starts the server and the captive-portal DNS, and adds a route for every
    /// registered page. Call it from the app that started the access point.
    bool begin();
    void end();
    /// Call this often. The server is synchronous, so a request waits for the
    /// next call.
    void poll();

    bool up() const { return _up; }

    /// Number of requests answered since begin().
    ///
    /// The panel shows it so a user can tell a phone that never joined from a
    /// page that fails to load.
    uint32_t served() const;

private:
    bool _up = false;
};

Console& console();

}  // namespace sd
