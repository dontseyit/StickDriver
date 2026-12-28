// -----------------------------------------------------------------------------
//  SENSORS reads whatever is plugged into PORT.A.
//
//  The app shows one page per part that answered. A launcher entry per sensor
//  would list thirty parts with twenty-nine of them unplugged.
//
//  Discovery is the address sweep BUS runs, followed by the registry's
//  identification step. An address suggests a part, and a part with an
//  identity register must return the right value before its driver is built.
//  The page header says "confirmed" for such a part and "by address" for the
//  others.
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
    .id       = "sensors",
    .title    = "SENSORS",
    .subtitle = "read what is plugged in",
    .group    = "PORT",
    .parent   = "port",
    .needs    = Cap::Display | Cap::PortA,
    .rotation = 1,
    .tickHz   = 20,
    .drawHz   = 5,
    .accent   = ui::theme::kOk,
    .what     = "Reads whatever is plugged into PORT.A, a page per part that answered.",
    .how      = "A pages through the parts that replied. B scans again.",
    .care     = "A part with an ID register must prove itself. One known only by address says so.",
};

constexpr int kMaxPages     = 6;
constexpr int kProbePerTick = 12;

class SensorsApp : public App {
public:
    void onStart() override {
        // BUS can leave the service on the internal bus, so select PORT.A.
        services().port().selectBus(PortService::Bus::PortA);
        rescan();
    }
    void onStop() override { clear(); }

    // -------------------------------------------------------------------------
    void onTick(uint32_t) override {
        auto& port = services().port();
        const uint32_t now = millis();

        if (_cursor <= PortService::kLastAddr) {
            findTick(port);
            return;
        }
        for (int i = 0; i < _n; ++i) _driver[i]->poll(port, now);
    }

    bool onEvent(const InputEvent& ev) override {
        if (ev.click(Btn::A) && _n > 1) {
            _page = (_page + 1) % _n;
            return true;
        }
        if (ev.click(Btn::B)) { rescan(); return true; }
        return false;
    }

    // -------------------------------------------------------------------------
    void onDraw(ui::Canvas& c) override {
        if (_cursor <= PortService::kLastAddr) { drawFinding(c); return; }
        if (_n == 0) { drawEmpty(c); return; }
        drawSensor(c);
    }

    const char* hintA() const override {
        if (_cursor <= PortService::kLastAddr) return "looking...";
        return _n > 1 ? "A next sensor" : nullptr;
    }
    const char* hintB() const override {
        if (_cursor <= PortService::kLastAddr) return nullptr;
        return "B scan again   hold B  back";
    }

    const char* badge() const override {
        if (_cursor <= PortService::kLastAddr || _n < 2) return nullptr;
        std::snprintf(_badge, sizeof(_badge), "%d/%d", _page + 1, _n);
        return _badge;
    }
    uint16_t badgeColour() const override { return ui::theme::kOk; }

private:
    // -------------------------------------------------------------------------
    //  Discovery
    // -------------------------------------------------------------------------
    void clear() {
        for (int i = 0; i < _n; ++i) { delete _driver[i]; _driver[i] = nullptr; }
        _n    = 0;
        _page = 0;
    }

    void rescan() {
        clear();
        _cursor = PortService::kFirstAddr;
    }

    void findTick(PortService& port) {
        auto& reg = sensors::SensorRegistry::instance();

        // Spread the sweep over ticks, as BUS does. It is 112 probes, and one
        // tick of them would stall a frame.
        for (int i = 0; i < kProbePerTick && _cursor <= PortService::kLastAddr;
             ++i, ++_cursor) {
            const uint8_t addr = static_cast<uint8_t>(_cursor);
            if (_n >= kMaxPages || !port.probe(addr)) continue;

            const sensors::SensorEntry* entry = reg.identify(port, addr);
            if (!entry) continue;

            sensors::SensorDriver* d = reg.create(*entry, addr);
            if (!d) continue;
            if (!d->begin(port, addr)) { delete d; continue; }
            _driver[_n++] = d;
        }
    }

    // -------------------------------------------------------------------------
    //  Drawing
    // -------------------------------------------------------------------------
    void drawFinding(ui::Canvas& c) {
        c.textAt(c.w() / 2, 44, "LOOKING FOR SENSORS", ui::theme::kDim,
                 &fonts::Font2, middle_center);

        const int span = PortService::kLastAddr - PortService::kFirstAddr + 1;
        const int done = _cursor - PortService::kFirstAddr;
        const int barW = c.w() - 40;
        c.drawRoundRect(20, 62, barW, 8, 2, ui::theme::kLine);
        c.fillRoundRect(20, 62, barW * done / span, 8, 2, ui::theme::kOk);

        char msg[32];
        std::snprintf(msg, sizeof(msg), "0x%02X", _cursor);
        c.textAt(c.w() / 2, 84, msg, ui::theme::kFaint, &fonts::Font0,
                 middle_center);
    }

    void drawEmpty(ui::Canvas& c) {
        c.textAt(c.w() / 2, 44, "NO SENSORS", ui::theme::kWarn, &fonts::Font2,
                 middle_center);
        c.textAt(c.w() / 2, 66, "nothing on PORT.A answered", ui::theme::kFaint,
                 &fonts::Font0, middle_center);
        c.textAt(c.w() / 2, 80, "BUS shows the raw bus",
                 ui::theme::kFaint, &fonts::Font0, middle_center);
    }

    void drawSensor(ui::Canvas& c) {
        const sensors::SensorDriver& d = *_driver[_page];
        const sensors::SensorInfo&   i = d.info();

        c.textAt(6, 22, i.name, ui::theme::kText, &fonts::Font2, middle_left);

        // The tag says whether the part proved its identity or is assumed
        // from its address.
        char tag[32];
        std::snprintf(tag, sizeof(tag), "0x%02X  %s", d.addr(),
                      i.hasId ? "confirmed" : "by address");
        c.textAt(c.w() - 6, 22, tag,
                 i.hasId ? ui::theme::kOk : ui::theme::kDim, &fonts::Font0,
                 middle_right);
        c.rule(30, ui::theme::kLine, 4);

        sensors::Reading r[sensors::kMaxReadings];
        const int        n = d.readings(r, sensors::kMaxReadings);
        if (n <= 0) return;

        const int top  = 36;
        const int rowH = (c.h() - ui::theme::kFootH - top) / n;
        const lgfx::IFont* big =
            (n >= 3) ? static_cast<const lgfx::IFont*>(&fonts::FreeSansBold12pt7b)
                     : static_cast<const lgfx::IFont*>(&fonts::FreeSansBold18pt7b);

        for (int k = 0; k < n; ++k) {
            const int y = top + rowH * k + rowH / 2;

            c.textAt(6, y, r[k].label, ui::theme::kDim, &fonts::Font0,
                     middle_left);

            char val[16];
            if (d.valid()) {
                std::snprintf(val, sizeof(val), "%.*f", r[k].decimals,
                              static_cast<double>(r[k].value));
            } else {
                std::snprintf(val, sizeof(val), "---");
            }
            c.textAt(c.w() - 44, y, val,
                     d.valid() ? ui::theme::kText : ui::theme::kFaint, big,
                     middle_right);
            c.textAt(c.w() - 40, y, r[k].unit, ui::theme::kDim, &fonts::Font2,
                     middle_left);
        }
    }

    // -------------------------------------------------------------------------
    sensors::SensorDriver* _driver[kMaxPages]{};
    int                    _n      = 0;
    int                    _page   = 0;
    int                    _cursor = PortService::kFirstAddr;

    mutable char _badge[28]{};  // room for any int, so the format cannot truncate
};

}  // namespace

SD_REGISTER_APP(SensorsApp, kInfo)

}  // namespace sd
