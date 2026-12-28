// -----------------------------------------------------------------------------
//  BUS shows what is on PORT.A.
//
//  It reports only whether a device answers and whether the wiring is sound.
//  The other port tools assume a device answers.
//
//  An empty sweep covers an empty port, a cable fault and a device hanging the
//  bus. The idle line levels tell them apart, so an empty sweep measures the
//  two lines and the header names the cause.
//
//  PortService's address table only suggests parts. Where a part has an
//  identity register, the sensor registry reads it and the row names the part.
//
//  BUS reads registers and never writes one. A write to an unknown register
//  can give a module a new I2C address that it keeps across power cycles.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "core/AppManager.h"
#include "core/AppRegistry.h"
#include "sensors/Sensor.h"
#include "services/ServiceHub.h"
#include "ui/Widgets.h"

#include <cstdio>

namespace sd {
namespace {

constexpr AppInfo kInfo{
    .id       = "i2c",
    .title    = "BUS",
    .subtitle = "what is on the bus",
    .group    = "PORT",
    .parent   = "port",
    .needs    = Cap::Display | Cap::PortA,
    .rotation = 1,
    .tickHz   = 20,
    .drawHz   = 10,
    .accent   = ui::theme::kCyan,
    .what     = "Live I2C scan of the expansion port, with candidate names and a register dump per device.",
    .how      = "A moves the cursor, B opens the device. A+B opens the menu.",
    .care     = "An address is a guess. With nothing answering it measures both lines and says why.",
};

constexpr int      kMaxFound     = 16;
constexpr int      kProbePerTick = 12;   ///< spreads a sweep over ticks
constexpr uint32_t kRescanMs     = 600;  ///< pause between sweeps
constexpr uint32_t kRereadMs     = 500;
constexpr uint32_t kWiringMs     = 3000;  ///< gap between wiring checks

constexpr int kRegPerPage = 64;
constexpr int kPages      = 4;  ///< the whole 8-bit register space
constexpr int kGiveUpAfter = 8;  ///< silent leading registers that end a read

class BusApp : public App {
public:
    // -------------------------------------------------------------------------
    void onStart() override {
        refreshWiring(millis());
        restartSweep(millis());
    }

    void onTick(uint32_t) override {
        const uint32_t now = millis();
        if (_state == kDump) { dumpTick(now); return; }
        if (_overlay != kNone) return;
        sweepTick(now);
    }

    // -------------------------------------------------------------------------
    bool onEvent(const InputEvent& ev) override {
        if (_overlay != kNone) return menuEvent(ev);

        if (ev.type == EvType::Menu) { openMenu(); return true; }

        if (_state == kDump) {
            if (ev.type == EvType::Back) { _state = kList; return true; }
            if (ev.click(Btn::A)) { _page = (_page + 1) % kPages; _readAt = 0; return true; }
            if (ev.click(Btn::B)) { _readAt = 0; return true; }
            return false;
        }

        if (ev.click(Btn::A) && _count) {
            _sel = (_sel + 1) % _count;
            return true;
        }
        if (ev.click(Btn::B) && _count) {
            _state  = kDump;
            _page   = 0;
            _readAt = 0;
            return true;
        }
        return false;
    }

    // -------------------------------------------------------------------------
    void onDraw(ui::Canvas& c) override {
        if (_overlay != kNone) { drawMenu(c); return; }
        if (_state == kDump)   { drawDump(c); return; }
        drawList(c);
    }

    const char* hintA() const override {
        if (_overlay != kNone) return "A move";
        if (_state == kDump)   return "A next page";
        return _count ? "A next device" : nullptr;
    }

    const char* hintB() const override {
        if (_overlay != kNone) return "B select";
        if (_state == kDump)   return "B re-read   hold B  list";
        return _count ? "B registers" : "hold B  back";
    }

    const char* badge() const override {
        static const char* const kTag[kPages] = {"1/4", "2/4", "3/4", "4/4"};
        if (_state != kDump || _overlay != kNone) return nullptr;
        return kTag[_page % kPages];
    }
    uint16_t badgeColour() const override { return ui::theme::kCyan; }

private:
    enum State   : uint8_t { kList, kDump };
    enum Overlay : uint8_t { kNone, kMenu };

    // -------------------------------------------------------------------------
    //  Sweep
    // -------------------------------------------------------------------------
    void restartSweep(uint32_t now) {
        _cursor    = PortService::kFirstAddr;
        _building  = 0;
        _sweepDone = now;
    }

    void sweepTick(uint32_t now) {
        auto& port = services().port();
        if (_cursor > PortService::kLastAddr) {
            if (now - _sweepDone >= kRescanMs) restartSweep(now);
            return;
        }

        // A sweep is 112 probes, and one tick of them would stall a frame. The
        // sweep spreads over ticks and publishes only the finished result.
        for (int i = 0; i < kProbePerTick && _cursor <= PortService::kLastAddr; ++i) {
            if (port.probe(static_cast<uint8_t>(_cursor)) && _building < kMaxFound)
                _build[_building++] = static_cast<uint8_t>(_cursor);
            ++_cursor;
        }
        if (_cursor <= PortService::kLastAddr) return;

        commit(now);
    }

    /// Publishes the finished sweep and keeps the cursor on the same address.
    void commit(uint32_t now) {
        const uint8_t was  = _count ? _found[_sel] : 0;
        const bool    lost = _count > 0;

        _count = _building;
        for (int i = 0; i < _count; ++i) _found[i] = _build[i];

        _sel = 0;
        for (int i = 0; i < _count; ++i) {
            if (_found[i] == was) { _sel = i; break; }
        }

        // Identify each address that answered. It costs one transaction per
        // candidate entry, so it runs once per sweep and never in a draw call.
        auto& reg  = sensors::SensorRegistry::instance();
        auto& port = services().port();
        for (int i = 0; i < _count; ++i) {
            const sensors::SensorEntry* e = reg.identify(port, _found[i]);
            _known[i] = (e && e->info->hasId) ? e : nullptr;
        }

        // Measure the lines only after an empty sweep, because the measurement
        // releases and restarts the I2C driver. It runs at once when the last
        // device vanishes, then every kWiringMs.
        if (_count == 0 && (lost || now - _wiringAt >= kWiringMs)) refreshWiring(now);

        _sweepDone = now;
    }

    void refreshWiring(uint32_t now) {
        _wiring   = services().port().checkWiring();
        _wiringAt = now;
    }

    // -------------------------------------------------------------------------
    //  Register dump
    // -------------------------------------------------------------------------
    void dumpTick(uint32_t now) {
        if (_readAt && now - _readAt < kRereadMs) return;
        _readAt = now;

        auto&         port = services().port();
        const uint8_t addr = _found[_sel];
        const int     base = _page * kRegPerPage;

        // Read one register per transaction. Many devices ignore the address
        // pointer and return the same byte, and a burst read would show that
        // as a plausible page.
        //
        // A silent register costs the 13 ms hardware bus timeout, so 64 of
        // them would block the screen for most of a second. When the first
        // eight are silent, the device has no register interface and the read
        // stops.
        _live = 0;
        for (int i = 0; i < kRegPerPage; ++i) {
            if (i == kGiveUpAfter && _live == 0) {
                for (int j = i; j < kRegPerPage; ++j) _ok[j] = false;
                break;
            }
            _ok[i] = port.readReg(addr, static_cast<uint8_t>(base + i), _val[i]);
            if (_ok[i]) ++_live;
        }
        // No register answered. Try a raw read, in case the device streams.
        _rawLen = 0;
        if (_live == 0 && port.readRaw(addr, _raw, sizeof(_raw))) _rawLen = sizeof(_raw);
    }

    // -------------------------------------------------------------------------
    //  Menu
    // -------------------------------------------------------------------------
    enum MenuId : uint8_t { kMiBus, kMiSpeed, kMiWiring, kMiRecover, kMiCount };

    void openMenu() {
        _overlay = kMenu;
        _menu.setCount(kMiCount);
    }

    bool menuEvent(const InputEvent& ev) {
        if (ev.type == EvType::Back || ev.type == EvType::Menu) { _overlay = kNone; return true; }
        if (ev.click(Btn::A)) { _menu.next(); return true; }
        if (ev.click(Btn::B)) { activate(_menu.selected()); return true; }
        return true;  // the menu consumes every other event
    }

    void activate(int id) {
        auto& port = services().port();
        switch (id) {
            case kMiBus:
                port.selectBus(port.external() ? PortService::Bus::Internal
                                               : PortService::Bus::PortA);
                _state = kList;
                _count = 0;
                refreshWiring(millis());
                restartSweep(millis());
                break;

            case kMiSpeed:
                port.setClockHz(port.clockHz() == 100000 ? 400000 : 100000);
                restartSweep(millis());
                break;

            case kMiWiring:
                refreshWiring(millis());
                _overlay = kNone;
                break;

            case kMiRecover:
                if (!port.external()) {
                    apps().toast("PORT.A only", ui::theme::kWarn);
                } else {
                    const bool freed = port.recover();
                    apps().toast(freed ? "bus released" : "line still low",
                                 freed ? ui::theme::kOk : ui::theme::kErr, 1600);
                }
                _overlay = kNone;
                restartSweep(millis());
                break;

            default: break;
        }
    }

    static void menuProvider(int index, ui::MenuItem& out, void* ctx) {
        static_cast<BusApp*>(ctx)->fillMenuItem(index, out);
    }

    void fillMenuItem(int index, ui::MenuItem& out) {
        auto& port = services().port();
        char* buf  = _mBuf[(index >= 0 && index < 4) ? index : 0];
        switch (index) {
            case kMiBus:
                out.title = "Bus";
                std::snprintf(buf, kMBufLen, "%s",
                              port.external() ? "PORT.A  G9 / G10"
                                              : "internal  G47 / G48");
                out.subtitle = buf;
                break;
            case kMiSpeed:
                out.title = "Clock";
                std::snprintf(buf, kMBufLen, "%u kHz  -  B to swap",
                              static_cast<unsigned>(port.clockHz() / 1000));
                out.subtitle = buf;
                break;
            case kMiWiring:
                out.title    = "Check wiring";
                out.subtitle = "measure the idle lines";
                break;
            default:
                out.title    = "Free a stuck bus";
                out.subtitle = "nine clocks and a stop";
                break;
        }
    }

    void drawMenu(ui::Canvas& c) {
        _menu.draw(c, ui::theme::kBarH + 2, c.h() - ui::theme::kFootH - 2,
                   menuProvider, this, ui::theme::kCyan);
    }

    // -------------------------------------------------------------------------
    //  List
    // -------------------------------------------------------------------------
    static const char* lineWord(PortService::Line l) {
        switch (l) {
            case PortService::Line::Idle:     return "up";
            case PortService::Line::Floating: return "floating";
            case PortService::Line::Held:     return "LOW";
            default:                          return "?";
        }
    }

    /// Writes the header line: the count of devices that answered, or the
    /// idle line levels when none did.
    void header(char* out, size_t len, uint16_t& colour) const {
        auto& port = services().port();
        const unsigned khz = static_cast<unsigned>(port.clockHz() / 1000);
        const char* where  = port.external() ? "PORT.A" : "INTERNAL";

        if (_count > 0) {
            colour = ui::theme::kOk;
            std::snprintf(out, len, "%s  %u kHz  %d found", where, khz, _count);
            return;
        }
        if (!port.external()) {
            colour = ui::theme::kWarn;
            std::snprintf(out, len, "INTERNAL  %u kHz  silent", khz);
            return;
        }
        if (_wiring.sda == PortService::Line::Held ||
            _wiring.scl == PortService::Line::Held) {
            colour = ui::theme::kErr;
            std::snprintf(out, len, "HELD LOW   SDA %s   SCL %s",
                          lineWord(_wiring.sda), lineWord(_wiring.scl));
            return;
        }
        if (_wiring.sda == PortService::Line::Idle &&
            _wiring.scl == PortService::Line::Idle) {
            colour = ui::theme::kWarn;
            std::snprintf(out, len, "wired, nothing answering");
            return;
        }
        colour = ui::theme::kDim;
        std::snprintf(out, len, "no pull-ups - port is empty");
    }

    void drawList(ui::Canvas& c) {
        char     msg[48];
        uint16_t colour = ui::theme::kDim;
        header(msg, sizeof(msg), colour);
        c.textAt(6, 22, msg, colour, &fonts::Font0, middle_left);
        c.rule(30, ui::theme::kLine, 4);

        if (_count == 0) {
            c.textAt(c.w() / 2, 62, "nothing on the bus", ui::theme::kFaint,
                     &fonts::Font2, middle_center);
            c.textAt(c.w() / 2, 82, hintFor(colour), ui::theme::kFaint,
                     &fonts::Font0, middle_center);
            return;
        }

        constexpr int kRowH = 17;
        constexpr int kTop  = 38;
        constexpr int kRows = 4;

        int top = _sel - kRows + 1;
        if (top < 0) top = 0;
        if (top > _count - kRows) top = _count - kRows;
        if (top < 0) top = 0;

        for (int row = 0; row < kRows && top + row < _count; ++row) {
            const int     idx  = top + row;
            const int     y    = kTop + row * kRowH;
            const uint8_t addr = _found[idx];
            const bool    sel  = idx == _sel;

            if (sel) {
                c.fillRoundRect(2, y - 8, c.w() - 4, 16, 3, ui::theme::kSurface);
                c.fillRect(2, y - 8, 3, 16, ui::theme::kCyan);
            }
            char hex[8];
            std::snprintf(hex, sizeof(hex), "0x%02X", addr);
            c.textAt(10, y, hex, sel ? ui::theme::kText : ui::theme::kDim,
                     &fonts::Font2, middle_left);

            if (_known[idx]) {
                c.textAt(58, y, _known[idx]->info->name,
                         sel ? ui::theme::kOk : ui::theme::kFaint,
                         &fonts::Font0, middle_left);
                // SENSORS reads a named part only when its entry has a driver.
                c.textAt(58 + 8 * 6 + 4, y,
                         _known[idx]->factory ? "confirmed" : "no driver",
                         ui::theme::kFaint, &fonts::Font0, middle_left);
            } else {
                const char* who = PortService::candidates(addr);
                c.textAt(58, y, who ? who : "unlisted",
                         sel ? ui::theme::kCyan : ui::theme::kFaint,
                         &fonts::Font0, middle_left);
            }
        }

        if (_count > kRows) {
            char more[28];  // room for any int, so the format cannot truncate
            std::snprintf(more, sizeof(more), "%d of %d", _sel + 1, _count);
            c.textAt(c.w() - 6, 114, more, ui::theme::kFaint, &fonts::Font0,
                     middle_right);
        }
    }

    /// Says what to try next, from the header colour of an empty sweep.
    static const char* hintFor(uint16_t colour) {
        if (colour == ui::theme::kErr)  return "a device is holding a line down";
        if (colour == ui::theme::kWarn) return "try the other clock speed";
        return "plug something into PORT.A";
    }

    // -------------------------------------------------------------------------
    //  Dump
    // -------------------------------------------------------------------------
    void drawDump(ui::Canvas& c) {
        const uint8_t addr = _found[_sel];
        char          hex[8];
        std::snprintf(hex, sizeof(hex), "0x%02X", addr);
        c.textAt(6, 22, hex, ui::theme::kText, &fonts::Font2, middle_left);

        const char* who = _known[_sel] ? _known[_sel]->info->name
                                       : PortService::candidates(addr);
        c.textAt(52, 22, who ? who : "unlisted",
                 _known[_sel] ? ui::theme::kOk : ui::theme::kCyan, &fonts::Font0,
                 middle_left);
        c.rule(30, ui::theme::kLine, 4);

        if (_live == 0) {
            c.textAt(c.w() / 2, 54, "no register map", ui::theme::kWarn,
                     &fonts::Font2, middle_center);
            if (_rawLen) {
                char raw[40];
                int  n = 0;
                for (int i = 0; i < _rawLen; ++i)
                    n += std::snprintf(raw + n, sizeof(raw) - n, "%02X ", _raw[i]);
                c.textAt(c.w() / 2, 78, raw, ui::theme::kText, &fonts::Font0,
                         middle_center);
                c.textAt(c.w() / 2, 94, "raw read, no register phase",
                         ui::theme::kFaint, &fonts::Font0, middle_center);
            } else {
                c.textAt(c.w() / 2, 78, "and it will not stream either",
                         ui::theme::kFaint, &fonts::Font0, middle_center);
            }
            return;
        }

        constexpr int kRowH = 10;
        const int     base  = _page * kRegPerPage;
        for (int row = 0; row < 8; ++row) {
            const int y = 38 + row * kRowH;
            char      label[6];
            std::snprintf(label, sizeof(label), "%02X", base + row * 8);
            c.textAt(6, y, label, ui::theme::kDim, &fonts::Font0, middle_left);

            for (int col = 0; col < 8; ++col) {
                const int i = row * 8 + col;
                char      cell[4];
                if (_ok[i]) std::snprintf(cell, sizeof(cell), "%02X", _val[i]);
                else        std::snprintf(cell, sizeof(cell), "--");
                c.textAt(26 + col * 20, y, cell,
                         _ok[i] ? ui::theme::kText : ui::theme::kFaint,
                         &fonts::Font0, middle_left);
            }
        }
    }

    // -------------------------------------------------------------------------
    static constexpr size_t kMBufLen = 28;

    ui::ListMenu _menu;
    char         _mBuf[4][kMBufLen]{};

    State   _state   = kList;
    Overlay _overlay = kNone;

    uint8_t _found[kMaxFound]{};
    const sensors::SensorEntry* _known[kMaxFound]{};  ///< confirmed by chip id
    uint8_t _build[kMaxFound]{};
    int     _count    = 0;
    int     _building = 0;
    int     _sel      = 0;
    int     _cursor   = PortService::kFirstAddr;

    PortService::Wiring _wiring;

    uint32_t _sweepDone = 0;
    uint32_t _wiringAt  = 0;
    uint32_t _readAt    = 0;

    int     _page = 0;
    uint8_t _val[kRegPerPage]{};
    bool    _ok[kRegPerPage]{};
    int     _live = 0;
    uint8_t _raw[8]{};
    int     _rawLen = 0;

};

}  // namespace

SD_REGISTER_APP(BusApp, kInfo)

}  // namespace sd
