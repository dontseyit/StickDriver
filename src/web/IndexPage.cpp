// -----------------------------------------------------------------------------
//  IndexPage: the front page, with the device's raw readings and a button per
//  registered page.
//
//  The base owns this page, so a firmware with no apps compiled in still serves
//  it. The captive portal redirects every unregistered request to "/", and
//  without a page there a phone gets a redirect to a redirect.
//
//  The buttons are the registry's nav labels, so adding or removing a page
//  needs no edit here.
//
//  The table shows the firmware version, uptime, battery, free memory, die
//  temperatures and CPU clock as raw readings. Put interpretation, mood and
//  history on /device.
// -----------------------------------------------------------------------------
#include "core/Version.h"
#include "mathx/Thermal.h"
#include "mathx/Words.h"
#include "services/PowerService.h"
#include "services/RadioService.h"
#include "services/ServiceHub.h"
#include "services/ThermalService.h"
#include "web/Console.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

namespace sd {
namespace {

/// Write a row per die temperature sensor that returned a reading. A sensor
/// with no reading gets no row, because a zero would look like a real reading.
///
/// The PMIC is left out. Its TEMP channel reads millivolts with no published
/// conversion to degrees; see services/ThermalService.h.
void dies(WebOut& o) {
    const ThermalReading& r = services().thermal().reading();
    for (int i = 0; i < kTempSourceCount; ++i) {
        const TempSource s = static_cast<TempSource>(i);
        if (s == TempSource::Pmic || !r.ok[i]) continue;
        o.row(tempSourceName(s), "%.1f &deg;C", static_cast<double>(r.c[i]));
    }
}

void vitals(WebOut& o) {
    auto& pwr = services().power();
    char  buf[32];

    o.put("<h2>DEVICE</h2><table>");

    o.row("firmware", "%s", kVersion);

    sayDurationLong(millis() / 1000u, buf, sizeof(buf));
    o.row("up", "%s", buf);

    // The percentage is -1 until the first poll, so show only the voltage.
    if (pwr.percent() >= 0) {
        o.row("battery", "%d %%<span class=r>%.2f V%s</span>", pwr.percent(),
              static_cast<double>(pwr.volts()),
              pwr.charging() ? " &middot; charging" : "");
    } else {
        o.row("battery", "%.2f V", static_cast<double>(pwr.volts()));
    }

    o.row("heap free", "%u KB",
          static_cast<unsigned>(ESP.getFreeHeap() >> 10));
    o.row("psram free", "%u / %u KB",
          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >> 10),
          static_cast<unsigned>(heap_caps_get_total_size(MALLOC_CAP_SPIRAM) >> 10));
    dies(o);
    o.row("cpu", "%u MHz", static_cast<unsigned>(getCpuFrequencyMhz()));

    o.put("</table>");
}

// -----------------------------------------------------------------------------
void indexPage(Page& p) {
    p.open();
    WebOut& o = p.out();

    auto&              radio  = services().radio();
    const int          phones = radio.apClients();
    const unsigned long served = static_cast<unsigned long>(console().served());

    o.put("<h1>STICKDRIVER</h1>");
    o.putf("<p class=sub>%s &middot; %d phone%s &middot; %lu page%s served</p>",
           radio.apAddress(), phones, phones == 1 ? "" : "s", served,
           served == 1 ? "" : "s");

    // The front page shows the navigation as buttons in the body. Calling
    // links() also keeps it out of this page's footer.
    p.links();

    vitals(o);
}

const char kNote[] PROGMEM =
    "<p class=foot>Read as the device is running. Nothing above is stored for "
    "this page and nothing is computed until you ask for it.</p>"
    "<p class=foot>The list is whatever this firmware has: every page comes "
    "from the feature that owns it, so one that was left out is simply not "
    "here.</p>";

constexpr PageInfo kIndexPage{
    .path   = "/",
    .method = Method::Get,
    .title  = "STICKDRIVER",
    .nav    = "the front page",
    .note   = kNote,
    .fn     = indexPage,
};

SD_REGISTER_PAGE(IndexPage, kIndexPage)

}  // namespace
}  // namespace sd
