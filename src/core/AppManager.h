#pragma once
// -----------------------------------------------------------------------------
//  AppManager: lifecycle, scheduling and the shared frame.
//
//  Owns the one canvas, runs each app at its declared tick and draw rates, and
//  keeps a small navigation stack so an app can open a sub-app and get control
//  back. It defers transitions to the end of a loop iteration, so an app can
//  close itself from inside its own event handler.
// -----------------------------------------------------------------------------
#include "core/App.h"
#include "ui/Canvas.h"

#include <cstdint>

namespace sd {

class AppManager {
public:
    static constexpr int kStackDepth = 6;

    static AppManager& instance();

    /// `homeId` is the app shown at boot and returned to by Back at depth 1.
    bool begin(const char* homeId);

    /// Runs one iteration. Call from Arduino loop().
    void loop();

    /// Queues a switch to `id`. Safe to call from an app callback.
    bool launch(const char* id);
    /// Queues a return to the previous app, or to home.
    void back();

    ui::Canvas& canvas() { return _canvas; }
    App*        current() { return _app; }

    /// Flash a short message over the current app.
    void toast(const char* msg, uint16_t colour = 0, uint32_t ms = 1200);

    /// Claim hardware beyond what the running app declared, for a capability it
    /// only sometimes needs. Pass 0 to return to the declared set. The next
    /// app starts with its own declared set, so an extra claim never outlives
    /// its app.
    void requestCaps(CapMask extra);

    /// Rotate the panel, for an app that reorients itself to how it is held. This
    /// and setChrome() last until the next app starts with its own declared
    /// values.
    ///
    /// Call from onTick. Calling from onDraw frees and reallocates the frame
    /// buffer mid-frame and pushes a buffer of the wrong shape.
    void setRotation(uint8_t rotation);

    /// Show or hide the status bar, the footer and any toast. Hide them for a
    /// view meant to be seen from across a room.
    void setChrome(bool on);
    bool chrome() const { return _chrome; }

    /// Stop pushing frames to the panel for `ms`. The screen keeps its last
    /// content, the SPI bus stays idle and the app keeps ticking. Use it to test
    /// whether display traffic couples into audio, an analogue input or a radio.
    void suspendDrawing(uint32_t ms);
    bool drawingSuspended() const;

private:
    AppManager() = default;

    void   startApp(const AppEntry& e);
    void   stopApp();
    void   applyRotation(uint8_t rotation);
    void   dispatchEvents();
    void   render(uint32_t nowMs);
    void   processPending();

    /// Dims the panel, then turns it off, after a period with no press or
    /// pick-up. The app keeps ticking, recording and serving.
    void   updateBacklight();
    void   wakeBacklight();

    ui::Canvas      _canvas;
    App*            _app        = nullptr;
    const char*     _homeId     = nullptr;

    const char* _stack[kStackDepth]{};
    int         _depth = 0;

    const char* _pendingLaunch = nullptr;
    bool        _pendingBack   = false;

    uint8_t  _rotation  = 0xFF;
    bool     _chrome    = true;
    uint32_t _lastTickUs = 0;
    uint32_t _lastDrawMs = 0;
    uint32_t _drawSuspendUntil = 0;
    uint32_t _tickAccUs  = 0;

    char     _toast[40]{};
    uint16_t _toastColour = 0;
    uint32_t _toastUntil  = 0;

    enum class Backlight : uint8_t { Awake, Dimmed, Blank };
    Backlight _backlight  = Backlight::Awake;
    /// Drops every event from a wake press until both buttons are up.
    bool      _wakeSwallow = false;
    /// The app's brightness before dimming started. A wake restores this value.
    /// It is zero until the first sample, and nothing dims before then.
    uint8_t  _wakeBright  = 0;
};

inline AppManager& apps() { return AppManager::instance(); }

}  // namespace sd
