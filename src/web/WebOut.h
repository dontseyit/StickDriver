#pragma once
// -----------------------------------------------------------------------------
//  WebOut: the write buffer between a page and the socket.
//
//  A page writes about two hundred small pieces, and each sendContent() blocks
//  the loop task that also runs the display and the buttons. WebOut collects
//  the pieces in a 1 KB buffer and sends it when full, so a page takes six or
//  seven writes. The buffer lives on the stack of the request.
//
//  Every page writes through this one class, so putf() has the same 512-byte
//  line everywhere.
//
//  WebOut stops writing once the reader has gone. NetworkClient::write retries
//  ten times with a one-second select each, so one write to a phone that has
//  stopped reading blocks for up to 10 s. The server runs synchronously from
//  loop(), so for that time the device ignores its buttons, freezes its screen
//  and answers no DHCP or ARP.
//
//  A ride download is about a hundred chunks. A captive-portal sheet closes
//  mid-download when it receives a file it cannot open. Without this check,
//  each remaining chunk blocks for 10 s, and the device stays unreachable for
//  minutes while the AP still beacons.
//
//  Before each chunk WebOut calls connected(), a non-blocking peek at the
//  socket. Once it returns false, WebOut discards all further output.
// -----------------------------------------------------------------------------
#include "mathx/NoteText.h"

#include <WebServer.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace sd {

class WebOut {
public:
    explicit WebOut(WebServer& s) : _s(s) {}
    ~WebOut() { flush(); }

    WebOut(const WebOut&)            = delete;
    WebOut& operator=(const WebOut&) = delete;

    /// True once the reader has disconnected. Check it in any long loop, and
    /// stop building the page when it is true.
    bool gone() {
        if (_gone) return true;
        // connected() peeks with MSG_DONTWAIT and does not block.
        if (_s.client().connected()) return false;
        _gone = true;
        return true;
    }

    void put(const char* text) {
        if (!text || gone()) return;
        const size_t n = std::strlen(text);
        if (n >= sizeof(_buf)) {   // longer than the buffer: send it on its own
            flush();
            _s.sendContent(text, n);
            return;
        }
        if (_used + n >= sizeof(_buf)) flush();
        std::memcpy(_buf + _used, text, n);
        _used += n;
    }

    /// Format into a 512-byte line and write it. An HTML format string alone
    /// can run to a few hundred bytes. Output past 512 bytes is cut silently,
    /// often mid-tag, so use put() for longer text.
    void putf(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
        char    line[512];
        va_list ap;
        va_start(ap, fmt);
        std::vsnprintf(line, sizeof(line), fmt, ap);
        va_end(ap);
        put(line);
    }

    /// HTML-escape `text` and write it, at any length. Use it for every string
    /// the page did not write itself, such as app titles and appraiser reasons.
    void escaped(const char* text) {
        char        chunk[192];
        const char* p = text ? text : "";
        while (*p) {
            const char* next = nullptr;
            htmlEscape(p, chunk, sizeof(chunk), &next);
            if (next == p) break;   // stop when htmlEscape makes no progress
            put(chunk);
            p = next;
        }
    }

    void row(const char* label, const char* fmt, ...)
        __attribute__((format(printf, 3, 4))) {
        char    val[192];
        va_list ap;
        va_start(ap, fmt);
        std::vsnprintf(val, sizeof(val), fmt, ap);
        va_end(ap);
        putf("<tr><td class=k>%s</td><td class=v>%s</td></tr>", label, val);
    }

    void flush() {
        if (!_used) return;
        // Discard the buffer once the reader has gone. A write to a reader
        // that has gone can block the device for 10 s.
        if (!gone()) _s.sendContent(_buf, _used);
        _used = 0;
    }

private:
    WebServer& _s;
    char       _buf[1024];
    size_t     _used = 0;
    bool       _gone = false;
};

}  // namespace sd
