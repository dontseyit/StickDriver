#include "web/Console.h"

#include "core/Log.h"

#include <DNSServer.h>
#include <WiFi.h>

#include <cstdio>
#include <cstring>

namespace sd {
namespace {

/// The server and the DNS responder exist only between begin() and end(), and
/// are null otherwise. WebServer handlers take no user pointer, so they reach
/// the server through these globals.
WebServer* g_server = nullptr;
DNSServer* g_dns    = nullptr;

constexpr uint16_t kDnsPort = 53;

uint32_t g_served = 0;

/// The head up to the title. A page supplies only the title, so every page gets
/// the same head and stylesheet.
const char kHeadTop[] PROGMEM =
    "<!doctype html><html lang=en><head><meta charset=utf-8>"
    "<meta name=viewport content=\"width=device-width,initial-scale=1\">"
    "<title>";

/// The stylesheet that every page on this device shares.
///
/// It holds the rules for the document, headings, tables, buttons, cards and
/// links. Put a rule that only one page needs, such as a chart's strokes or a
/// form's box, in that page's PageInfo::css. Keep app names out of kStyle.
const char kStyle[] PROGMEM =
    "</title><style>"
    ":root{color-scheme:dark}"
    "*{box-sizing:border-box}"
    "body{margin:0;padding:16px;background:#0a0c10;color:#e6edf3;"
    "font:16px/1.5 -apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif}"
    "h1{margin:0 0 2px;font-size:15px;letter-spacing:.18em;color:#ffb300}"
    ".sub{margin:0 0 16px;font-size:12px;color:#7d8590}"
    "h2{margin:18px 0 4px;font-size:12px;letter-spacing:.14em;color:#39c5cf}"
    "h3{margin:14px 0 2px;font-size:11px;letter-spacing:.14em;color:#7d8590}"
    "a{color:#39c5cf}"
    "table{width:100%;border-collapse:collapse;font-size:13px}"
    "td{padding:3px 0;border-bottom:1px solid #161a22}"
    "td.k{color:#e6edf3}"
    "td.v{text-align:right;color:#7d8590;font-variant-numeric:tabular-nums}"
    "td.v .r{display:block;font-size:11px;color:#4a525e}"
    "button{font:inherit;border:0;border-radius:8px;padding:11px 16px;cursor:pointer}"
    ".save{width:100%;margin-top:8px;background:#ffb300;color:#0a0c10;font-weight:600}"
    ".del{background:transparent;color:#f85149;padding:4px 0;font-size:13px}"
    // A card holds one record of a list, such as a note or a ride.
    ".card{background:#161a22;border:1px solid #2a313d;border-radius:8px;"
    "padding:12px 14px;margin-top:12px}"
    // A .nav link is a full-width button sized for a thumb. CSS adds the
    // chevron, so a page writes only the label.
    ".nav{display:block;background:#161a22;border:1px solid #2a313d;"
    "border-radius:8px;padding:13px 14px;margin-top:8px;color:#e6edf3;"
    "text-decoration:none}"
    // Keep the backslash doubled. The stylesheet then receives \203a, and CSS
    // reads it as U+203A. With one backslash, C++ reads \203 as octal.
    ".nav:after{content:'\\203a';float:right;color:#4a525e}"
    ".foot{margin-top:22px;font-size:12px;color:#4a525e}"
    ".foot b{color:#7d8590;font-weight:600}";

/// Closes the style block and the head, after the page's own rules.
const char kHeadEnd[] PROGMEM = "</style></head><body>";

HTTPMethod httpMethodOf(Method m) {
    return (m == Method::Post) ? HTTP_POST : HTTP_GET;
}

/// Answer one request with the page registered for it. The Page lives on the
/// stack, so its destructor closes the document on every return path.
void serve(const PageInfo& info) {
    if (!g_server) return;
    ++g_served;
    Page p(*g_server, info);
    info.fn(p);
}

/// Redirect any unregistered request to the front page. A phone checks
/// connectivity by fetching a known URL, and any other answer makes it open a
/// sign-in sheet at the redirect target. The Location is an absolute URL so the
/// phone gets the host.
void elsewhere() {
    if (!g_server) return;
    char url[48];
    std::snprintf(url, sizeof(url), "http://%s/",
                  WiFi.softAPIP().toString().c_str());
    g_server->sendHeader("Location", url);
    g_server->send(302, "text/plain", "");
}

}  // namespace

// -----------------------------------------------------------------------------
void Page::open(const char* title) {
    if (_opened) return;
    _opened = true;

    // The body is chunked because its length is unknown until the page has
    // written it.
    _srv.setContentLength(CONTENT_LENGTH_UNKNOWN);
    _srv.send(200, "text/html; charset=utf-8", "");
    _srv.sendContent_P(kHeadTop);
    _out.escaped(title ? title : "");
    _out.flush();
    _srv.sendContent_P(kStyle);
    // The page's own rules go in the same <style> block, after the shared
    // rules, so they override shared rules of equal specificity.
    if (_info.css) { _out.put(_info.css); _out.flush(); }
    _srv.sendContent_P(kHeadEnd);
}

Page::~Page() {
    if (!_opened) return;

    // The note is HTML and goes out unchanged. Write it with put(). Notes run
    // to several hundred bytes, and putf() truncates silently past 512.
    if (_info.note) _out.put(_info.note);

    // The footer links come from the registry, so a page removed from the
    // firmware drops out of every footer. A page that called links() gets no
    // footer links.
    if (!_linked) {
        const PageInfo* nav[PageRegistry::kMaxPages];
        const int       n = PageRegistry::instance().navFor(
            _info.path, nav, PageRegistry::kMaxPages);
        if (n > 0) {
            _out.put("<p class=foot>");
            for (int i = 0; i < n; ++i) {
                if (i) _out.put(" &middot; ");
                _out.putf("<a href=%s>%s</a>", nav[i]->path, nav[i]->nav);
            }
            _out.put("</p>");
        }
    }

    _out.put("</body></html>");
    _out.flush();
    // A zero-length chunk ends a chunked body. Without it the phone waits for
    // more data until it times out, and the page renders late or never.
    _srv.sendContent("", 0);
}

void Page::links() {
    if (_linked) return;
    _linked = true;

    const PageInfo* nav[PageRegistry::kMaxPages];
    const int       n =
        PageRegistry::instance().navFor(_info.path, nav, PageRegistry::kMaxPages);
    for (int i = 0; i < n; ++i) {
        _out.putf("<a class=nav href=%s>%s</a>", nav[i]->path, nav[i]->nav);
    }
}

uint32_t Page::id() const {
    if (!_srv.hasArg("id")) return 0;
    const long v = _srv.arg("id").toInt();
    return (v > 0) ? static_cast<uint32_t>(v) : 0u;
}

void Page::seeOther(const char* path) {
    _srv.sendHeader("Location", path);
    _srv.send(303, "text/plain", "");
}

// -----------------------------------------------------------------------------
Console& console() {
    static Console c;
    return c;
}

uint32_t Console::served() const { return g_served; }

bool Console::begin() {
    if (_up) return true;
    g_served = 0;

    g_server = new WebServer(kPort);
    if (!g_server) return false;

    PageRegistry& reg = PageRegistry::instance();
    for (size_t i = 0; i < reg.count(); ++i) {
        const PageInfo* info = &reg.at(i);
        g_server->on(info->path, httpMethodOf(info->method),
                     [info] { serve(*info); });
    }

    // Every other path gets the redirect, including each connectivity check a
    // phone makes.
    g_server->onNotFound(elsewhere);
    g_server->begin();

    g_dns = new DNSServer();
    if (g_dns) {
        // Answer every name with the access point's address. The 30 s TTL makes
        // a phone drop the cached answer soon after it leaves the network.
        g_dns->setTTL(30);
        g_dns->setErrorReplyCode(DNSReplyCode::NoError);
        if (!g_dns->start(kDnsPort, "*", WiFi.softAPIP())) {
            SD_LOGW("web", "dns would not start - portal will not pop");
            delete g_dns;
            g_dns = nullptr;
        }
    }

    _up = true;
    SD_LOGI("web", "console up on port %u, %u pages",
            static_cast<unsigned>(kPort), static_cast<unsigned>(reg.count()));
    return true;
}

void Console::end() {
    if (g_dns) { g_dns->stop(); delete g_dns; g_dns = nullptr; }
    if (g_server) { g_server->stop(); delete g_server; g_server = nullptr; }
    _up = false;
}

void Console::poll() {
    if (!_up) return;
    // Serve DNS before HTTP. A phone sends no request to the server until its
    // name lookup succeeds.
    if (g_dns) g_dns->processNextRequest();
    if (g_server) g_server->handleClient();
}

}  // namespace sd
