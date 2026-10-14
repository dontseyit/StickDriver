#pragma once
// -----------------------------------------------------------------------------
//  The app contract.
//
//  Every feature of the device is an App, including the launcher. Each app has
//  a static AppInfo and a factory that builds the app on demand. An app that
//  is not running uses only the memory of its AppInfo.
//
//  To add an app, write one .cpp file that ends in SD_REGISTER_APP(...).
// -----------------------------------------------------------------------------
#include "core/Caps.h"
#include "core/Event.h"

#include <cstdint>

namespace sd {

namespace ui { class Canvas; }

// -----------------------------------------------------------------------------
struct AppInfo {
    const char* id       = "";       ///< stable identifier; also the NVS namespace
    const char* title    = "";       ///< shown in the launcher
    const char* subtitle = "";       ///< one-line description
    const char* group    = "MISC";   ///< kind of tool, shown by HELP
    /// Sets the tool's position in the launcher. Lower values come first, and
    /// tools with the same value sort by title. No other field affects the order.
    ///
    /// Tools are numbered in tens, so a tool can move or be inserted without
    /// renumbering its neighbours. The default puts a new tool after all
    /// numbered tools and before HELP. HELP is always last.
    uint8_t     order    = 200;
    /// Id of the app that lists this one in place of the launcher. Each game
    /// sets it to "games". The launcher skips apps with a parent, and the
    /// parent lists every app that names it. Back inside a nested app returns
    /// to the parent.
    const char* parent   = nullptr;
    CapMask     needs    = 0;        ///< hardware acquired before onStart()
    uint8_t     rotation = 1;        ///< 0/2 = portrait 135x240, 1/3 = landscape
    uint16_t    tickHz   = 30;       ///< desired onTick() rate
    uint16_t    drawHz   = 30;       ///< desired onDraw() rate
    /// Core clock in MHz while this app runs. The default is 240.
    ///
    /// A tool that draws a list and waits for a press can set 160 and idle at
    /// 27.6 mA instead of 32.9 mA. APB stays at 80 MHz on the S3 at any core
    /// clock, so display SPI and I2S timing does not change. Keep 240 for
    /// compute-bound work, where a lower clock saves nothing.
    uint16_t    cpuMhz   = 240;
    /// Seconds without a press or a pick-up before the panel dims. The default,
    /// 0, uses the value set on SYSTEM's SETTINGS page. A tool the user listens
    /// to without watching can set fewer seconds to save power. Blanking still
    /// happens after the framework's fixed three minutes.
    uint16_t    dimAfterSec = 0;
    uint16_t    accent   = 0;        ///< RGB565 accent, 0 = use the theme default
    bool        fullscreen = false;  ///< suppress the framework status bar/footer

    // -- for the HELP app ----------------------------------------------------
    /// HELP shows these three strings for every registered app.
    ///
    /// Keep them short. A page on the 240x135 panel holds about eight lines,
    /// and a debug build of HELP warns when a string does not fit.
    const char* what = nullptr;  ///< what the tool is, in a sentence or two
    const char* how  = nullptr;  ///< how to operate it
    const char* care = nullptr;  ///< what the user must watch out for
};

class App;
using AppFactory = App* (*)();

// -----------------------------------------------------------------------------
class App {
public:
    virtual ~App() = default;

    /// Called once after the app's capabilities have been acquired.
    virtual void onStart() {}
    /// Called once before its capabilities are released. Persist state here.
    virtual void onStop() {}

    /// One input gesture. Return true to consume it; unconsumed Back events
    /// close the app.
    virtual bool onEvent(const InputEvent& ev) { (void)ev; return false; }

    /// Fixed-rate logic, `dtUs` microseconds since the previous tick.
    virtual void onTick(uint32_t dtUs) { (void)dtUs; }

    /// Render a whole frame. The canvas is already cleared, and the framework
    /// pushes it to the panel, so apps never show a torn frame.
    virtual void onDraw(ui::Canvas& c) { (void)c; }

    /// Optional per-app hint line drawn by the framework in the footer.
    virtual const char* hintA() const { return nullptr; }
    virtual const char* hintB() const { return nullptr; }

    /// Optional short tag in the status bar, e.g. "CAL" or "REC".
    virtual const char* badge() const { return nullptr; }
    virtual uint16_t    badgeColour() const { return 0; }

    const AppInfo& info() const { return *_info; }

private:
    friend class AppManager;
    const AppInfo* _info = nullptr;
};

// -----------------------------------------------------------------------------
//  Registration
// -----------------------------------------------------------------------------
struct AppEntry {
    const AppInfo* info    = nullptr;
    AppFactory     factory = nullptr;
};

/// Constructing one of these at namespace scope adds the app to the registry.
struct AppRegistrar {
    AppRegistrar(const AppInfo& info, AppFactory factory);
};

/// Place at the bottom of an app's .cpp, next to its `kInfo`.
#define SD_REGISTER_APP(Class, INFO)                                      \
    static ::sd::App* Class##_factory() { return new Class(); }           \
    static const ::sd::AppRegistrar Class##_registrar{(INFO),             \
                                                      Class##_factory};

}  // namespace sd
