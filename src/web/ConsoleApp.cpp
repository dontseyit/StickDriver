// -----------------------------------------------------------------------------
//  CONSOLE: this device, on a phone.
//
//  This app owns the access point, its key and the web server. Pages register
//  through web/PageRegistry.h, and the front page is web/IndexPage.cpp.
//
//  The access point uses WPA2 with a key generated once per device and shown
//  on the screen. Keep it closed. An open network would let anyone within about
//  30 m read everything the pages serve, notes included, while the app runs.
//
//  The key comes from esp_random() over an alphabet with no O/0 or I/l/1, so a
//  user can copy it from the 240x135 panel into a phone. It is stored in NVS
//  under this app's id.
//
//  The framework chrome is off so the QR fits. The payload needs QR version 3
//  (29 modules) at 3 px per module, plus a 4-module quiet zone on each side:
//  29*3 + 8*3 = 111 px of the 135 px panel height. The screen draws its own
//  footer.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "core/AppManager.h"
#include "mathx/WifiQr.h"
#include "services/ServiceHub.h"
#include "services/Settings.h"
#include "ui/Widgets.h"
#include "web/Console.h"

#include <esp_random.h>

#include <cstdio>
#include <cstring>

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "console",
    .title    = "CONSOLE",
    .subtitle = "this device, on a phone",
    .group    = "SYS",
    .order    = 20,
    .needs    = Cap::Display | Cap::WiFi,
    .rotation = 1,
    // Set above the loop's own rate. The web server is synchronous, so a
    // request waits for the next poll.
    .tickHz   = 1000,
    .drawHz   = 8,
    .accent   = ui::theme::kAccent,
    .what     = "Raises its own WiFi network and serves this device to a phone: the numbers it reads, and a page per feature.",
    .how      = "Scan the code to join. The front page opens by itself; everything else is a button on it. Hold A for a new key.",
    .care     = "The network exists only while this app is open.",
};

/// Leaves out O/0 and I/l/1, so a user can copy the key from the panel without
/// mistakes.
constexpr char kKeyAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
constexpr int  kKeyLen        = 8;   ///< the WPA2 minimum

/// The SSID is fixed, with no MAC suffix. Two devices in one room show two
/// networks with this name and different keys, and a phone picks one by signal
/// strength and can fail to join it.
constexpr const char* kSsid = "StickDriver";

constexpr uint8_t kApChannel = 6;
constexpr int     kQrBox     = 111;

constexpr const char* kNs     = "console";
constexpr const char* kKeyKey = "apkey";

class ConsoleApp : public App {
public:
    void onStart() override { loadKey(); }

    void onStop() override {
        console().end();
        // Restore the chrome turned off for the QR. Every later app draws on
        // the same framework canvas.
        apps().setChrome(true);
        // The framework turns the radio off when it releases Cap::WiFi.
    }

    void onTick(uint32_t) override {
        // Run blocking work only after the first frame is on screen. Starting
        // the access point takes a moment, and a blank screen during it looks
        // like a hang.
        if (!_drawn) return;
        if (!_booted) { boot(); return; }
        console().poll();
    }

    bool onEvent(const InputEvent& ev) override {
        // Holding A makes a new key. Leave every other event, Back included, to
        // the framework.
        if (ev.longPress(Btn::A)) { newKey(); return true; }
        return false;
    }

    void onDraw(ui::Canvas& c) override {
        if (!_drawn) {
            _drawn = true;
            // Turn the chrome off here, and keep the call out of onStart.
            // setChrome takes effect only on the next frame, and from onStart
            // the first frame would show the status bar over the QR.
            apps().setChrome(false);
        }

        if (_fault[0]) {
            c.textAt(c.w() / 2, c.h() / 2, _fault, ui::theme::kErr,
                     &fonts::Font2, middle_center);
            return;
        }

        auto& radio = services().radio();

        // The QR code holds the SSID and the key, so a phone joins with one
        // scan.
        if (_qr[0]) c.qrcode(_qr, 6, 12, kQrBox, 1, /*margin*/ true);

        const int col = 6 + kQrBox + 9;
        c.textAt(col, 24, "SCAN TO JOIN", ui::theme::kDim, &fonts::Font0,
                 middle_left);
        c.textAt(col, 44, kSsid, ui::theme::kAccent, &fonts::Font2, middle_left);

        // The key also appears as text, for a phone whose camera cannot read
        // the code.
        c.textAt(col, 62, "KEY", ui::theme::kDim, &fonts::Font0, middle_left);
        c.textAt(col, 78, radio.apUp() ? _key : "--", ui::theme::kText,
                 &fonts::Font2, middle_left);

        const int n = radio.apClients();
        c.textf(col, 100, n ? ui::theme::kOk : ui::theme::kFaint, &fonts::Font0,
                middle_left, n ? "%d phone%s on" : "no phone yet", n,
                n == 1 ? "" : "s");

        // The served count tells "no phone joined" apart from "the page does
        // not load".
        const unsigned long served =
            static_cast<unsigned long>(console().served());
        c.textf(col, 112, ui::theme::kFaint, &fonts::Font0, middle_left,
                served == 1 ? "%lu page served" : "%lu pages served", served);

        // The chrome is off, so this screen draws its own footer.
        c.textAt(6, 130, "hold A new key   hold B back", ui::theme::kFaint,
                 &fonts::Font0, middle_left);
    }

    const char* badge() const override { return nullptr; }

private:
    void boot() {
        _booted = true;
        if (!services().radio().beginAp(kSsid, _key, kApChannel)) {
            std::snprintf(_fault, sizeof(_fault), "the radio refused AP mode");
            return;
        }
        if (!console().begin()) {
            std::snprintf(_fault, sizeof(_fault), "no memory for the server");
            return;
        }
        buildQr();
    }

    void loadKey() {
        Settings st(kNs, /*readOnly*/ true);
        char     buf[kKeyLen + 1]{};
        if (st.ok() && st.getBlob(kKeyKey, buf, kKeyLen) && buf[0]) {
            std::memcpy(_key, buf, kKeyLen);
            _key[kKeyLen] = '\0';
            buildQr();
            return;
        }
        newKey();
    }

    void newKey() {
        constexpr int kAlphabet = static_cast<int>(sizeof(kKeyAlphabet)) - 1;
        for (int i = 0; i < kKeyLen; ++i) {
            // Keep the alphabet at 32 characters so this modulo has no bias.
            _key[i] = kKeyAlphabet[esp_random() % static_cast<uint32_t>(kAlphabet)];
        }
        _key[kKeyLen] = '\0';

        Settings st(kNs, /*readOnly*/ false);
        if (st.ok()) st.putBlob(kKeyKey, _key, kKeyLen);

        if (_booted && !_fault[0]) {
            // Restart the AP with the new key. Otherwise the screen shows a key
            // the running network does not use.
            services().radio().beginAp(kSsid, _key, kApChannel);
        }
        buildQr();
    }

    /// Build the QR payload that a phone camera reads as a network to join.
    void buildQr() { wifiQrPayload(kSsid, _key, _qr, sizeof(_qr)); }

    char _key[kKeyLen + 1]{};
    char _qr[96]{};
    char _fault[48]{};
    bool _booted = false;
    bool _drawn  = false;
};

SD_REGISTER_APP(ConsoleApp, kInfo)

}  // namespace
}  // namespace sd
