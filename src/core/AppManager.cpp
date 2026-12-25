#include "core/AppManager.h"

#include "core/AppRegistry.h"
#include "core/Log.h"
#include "services/ServiceHub.h"
#include "services/SystemSettings.h"
#include "ui/Widgets.h"

#include <M5Unified.h>

#include <cstring>

namespace sd {

AppManager& AppManager::instance() {
    static AppManager mgr;
    return mgr;
}

// -----------------------------------------------------------------------------
void AppManager::applyRotation(uint8_t rotation) {
    if (rotation == _rotation) return;
    _rotation = rotation;
    M5.Display.setRotation(rotation);

    // Portrait and landscape buffers have the same size, so the reallocation
    // reuses the freed block and does not fragment the heap.
    _canvas.deleteSprite();
    if (!_canvas.allocate(M5.Display.width(), M5.Display.height())) {
        SD_LOGE("mgr", "frame buffer allocation failed");
    }
}

bool AppManager::begin(const char* homeId) {
    AppRegistry::instance().sort();
    _homeId = homeId;

    if (!AppRegistry::instance().find(homeId)) {
        SD_LOGE("mgr", "home app '%s' is not registered", homeId ? homeId : "(null)");
        return false;
    }
    _depth      = 0;
    _lastTickUs = micros();

    if (!launch(homeId)) return false;
    processPending();
    return _app != nullptr;
}

// -----------------------------------------------------------------------------
bool AppManager::launch(const char* id) {
    if (!AppRegistry::instance().find(id)) {
        SD_LOGW("mgr", "no such app '%s'", id ? id : "(null)");
        return false;
    }
    _pendingLaunch = id;
    _pendingBack   = false;
    return true;
}

void AppManager::back() {
    _pendingBack   = true;
    _pendingLaunch = nullptr;
}

void AppManager::startApp(const AppEntry& e) {
    // Set the clock before the capabilities, so it never changes under a radio
    // this app has just claimed. Every start sets it, like rotation, so the next
    // app never inherits a raised clock.
    setCpuFrequencyMhz(e.info->cpuMhz);
    // The IMU stays up between two apps that both hold it, so its rate resets
    // here too, like the clock.
    services().imu().setSampleRate(ImuService::kDefaultHz);

    services().applyCaps(e.info->needs);

    _app = e.factory();
    if (!_app) {
        SD_LOGE("mgr", "factory for '%s' returned null", e.info->id);
        return;
    }
    _app->_info = e.info;

    applyRotation(e.info->rotation);
    // Reset the outgoing app's presentation overrides before the next app
    // draws, and clear its toast. Toasts last a second or more and B-hold fires
    // at 550 ms, so an old toast would draw over the next app's first frames.
    _chrome     = true;
    _toastUntil = 0;
    services().input().flush();

    _lastTickUs = micros();
    _tickAccUs  = 0;
    _lastDrawMs = 0;

    _app->onStart();
    services().mood().noteAppStart(e.info->id, e.info->title);
    SD_LOGI("mgr", "started '%s'", e.info->id);
}

void AppManager::stopApp() {
    if (!_app) return;
    SD_LOGI("mgr", "stopping '%s'", _app->info().id);
    services().mood().noteAppStop();
    _app->onStop();
    delete _app;
    _app = nullptr;
}

void AppManager::processPending() {
    if (_pendingBack) {
        _pendingBack = false;
        // At depth 1, Back goes home, or does nothing when home is showing.
        if (_depth > 1) {
            --_depth;
            const AppEntry* e = AppRegistry::instance().find(_stack[_depth - 1]);
            if (e) {
                stopApp();
                startApp(*e);
            }
        } else if (_depth == 1 && std::strcmp(_stack[0], _homeId) != 0) {
            _pendingLaunch = _homeId;
            _depth         = 0;
        }
    }

    if (_pendingLaunch) {
        const char*     id = _pendingLaunch;
        const AppEntry* e  = AppRegistry::instance().find(id);
        _pendingLaunch     = nullptr;
        if (!e) return;

        stopApp();

        // Launching home resets the stack, so repeated trips between the
        // launcher and a tool cannot overflow it.
        if (std::strcmp(id, _homeId) == 0) {
            _depth = 0;
        }
        if (_depth < kStackDepth) {
            _stack[_depth++] = e->info->id;
        } else {
            _stack[kStackDepth - 1] = e->info->id;
        }
        startApp(*e);
    }
}

// -----------------------------------------------------------------------------
void AppManager::dispatchEvents() {
    auto& in = services().input();
    while (true) {
        const InputEvent ev = in.next();
        if (!ev) break;
        // Report gestures to the mood model here. This loop is the one place
        // that sees every gesture, consumed or not.
        services().mood().noteInput(ev);

        // A press on a blanked panel only wakes it, and the app never receives
        // it. A press to check a running recording or server cannot stop it.
        // Presses on a dimmed panel reach the app as normal.
        if (_backlight == Backlight::Blank) {
            wakeBacklight();
            _wakeSwallow = true;
            continue;
        }
        // One poll can queue a tap's Release and Click together, and a held
        // press keeps queueing. Drop all of the waking press.
        if (_wakeSwallow || !_app) continue;

        if (_app->onEvent(ev)) continue;

        // Handle unconsumed Back and Menu here, so every app has a working
        // exit.
        if (ev.type == EvType::Back) back();
        else if (ev.type == EvType::Menu) launch(_homeId);
    }
    if (_wakeSwallow && !in.down(Btn::A) && !in.down(Btn::B)) _wakeSwallow = false;
}

// -----------------------------------------------------------------------------
//  Backlight
// -----------------------------------------------------------------------------
/// Dims and blanks only the panel. The app keeps running with all its
/// capabilities and gets no notice. Blanking stops the 64 KB frame pushes over
/// SPI.
void AppManager::updateBacklight() {
    const uint8_t now = M5.Display.getBrightness();
    // Sample the brightness to restore while awake, so it follows the app.
    // Skip zero, or an app that blanks the panel on purpose would wake dark.
    if (_backlight == Backlight::Awake && now > 0) _wakeBright = now;
    if (_wakeBright == 0) return;   // no sample to restore yet

    // The mood model owns the idle clock. It resets on a press or a pick-up,
    // so a tool watched while held never goes dark.
    const uint32_t idle = services().mood().idleSec();

    // Use the app's value, or the device setting when the app sets 0. See
    // AppInfo::dimAfterSec.
    uint32_t dimAfter = _app ? _app->info().dimAfterSec : 0;
    if (dimAfter == 0) dimAfter = systemSettings().dimAfterSec();

    const uint16_t sleepAfter = systemSettings().sleepAfterSec();

    // Check blanking first. When sleepAfter is no later than dimAfter, the panel
    // goes straight from lit to dark and never dims.
    if (sleepAfter != SystemSettings::kNeverSleep && idle >= sleepAfter) {
        if (_backlight != Backlight::Blank) {
            _backlight = Backlight::Blank;
            M5.Display.setBrightness(0);
        }
        return;
    }

    if (idle < dimAfter) {
        wakeBacklight();
    } else if (_backlight == Backlight::Awake) {
        _backlight = Backlight::Dimmed;
        // dimBrightness() is a percentage cut from the set brightness, so a
        // panel set low dims to a lower level than a bright one.
        M5.Display.setBrightness(systemSettings().dimBrightness());
    }
}

void AppManager::wakeBacklight() {
    if (_backlight == Backlight::Awake) return;
    _backlight = Backlight::Awake;
    M5.Display.setBrightness(_wakeBright);
    // Draw at once, without waiting for the next drawHz slot. A panel that
    // lights up on an old frame looks hung.
    _lastDrawMs = 0;
}

void AppManager::toast(const char* msg, uint16_t colour, uint32_t ms) {
    std::strncpy(_toast, msg ? msg : "", sizeof(_toast) - 1);
    _toast[sizeof(_toast) - 1] = '\0';
    _toastColour = colour ? colour : ui::theme::kAccent;
    _toastUntil  = millis() + ms;
    // Zero means "no toast", so move a deadline that wraps to zero onto 1.
    if (_toastUntil == 0) _toastUntil = 1;
}

void AppManager::requestCaps(CapMask extra) {
    if (_app) services().applyCaps(_app->info().needs | extra);
}

void AppManager::setRotation(uint8_t rotation) { applyRotation(rotation & 3); }

void AppManager::setChrome(bool on) { _chrome = on; }

void AppManager::suspendDrawing(uint32_t ms) {
    _drawSuspendUntil = millis() + ms;
    if (_drawSuspendUntil == 0) _drawSuspendUntil = 1;   // 0 = not suspended
}

bool AppManager::drawingSuspended() const {
    // Compare by signed difference. millis() wraps every 49.7 days, and a
    // direct comparison then gives the wrong answer for the whole timeout.
    return _drawSuspendUntil != 0 &&
           static_cast<int32_t>(millis() - _drawSuspendUntil) < 0;
}

void AppManager::render(uint32_t nowMs) {
    if (!_app || _canvas.w() == 0) return;

    const AppInfo& info   = _app->info();
    const uint16_t accent = info.accent ? info.accent : ui::theme::kAccent;
    const bool     chrome = !info.fullscreen && _chrome;

    _canvas.fillSprite(ui::theme::kBg);

    if (chrome) {
        ui::StatusInfo st;
        st.title       = info.title;
        st.badge       = _app->badge();
        st.badgeColour = _app->badgeColour() ? _app->badgeColour() : accent;
        st.batteryPct  = services().power().percent();
        st.charging    = services().power().charging();
        st.libraryMode = systemSettings().libraryMode();
        st.accent      = accent;
        ui::drawStatusBar(_canvas, st);
    }

    _app->onDraw(_canvas);

    if (chrome) ui::drawFooter(_canvas, _app->hintA(), _app->hintB());

    // Toasts are part of the chrome.
    if (chrome && _toastUntil != 0 &&
        static_cast<int32_t>(nowMs - _toastUntil) < 0) {
        ui::drawToast(_canvas, _toast, _toastColour);
    }

    _canvas.pushSprite(0, 0);
}

// -----------------------------------------------------------------------------
void AppManager::loop() {
    M5.update();

    const uint32_t nowMs = millis();
    const uint32_t nowUs = micros();

    services().power().refresh(nowMs);
    services().input().poll(nowMs);
    // Tick thermal before mood, because mood reads thermal's air estimate.
    services().thermal().tick(nowMs);
    // Mood ticks every loop, whichever app is open.
    services().mood().tick(nowMs);

    dispatchEvents();
    updateBacklight();

    if (_app) {
        const AppInfo& info = _app->info();

        const uint32_t dtUs = nowUs - _lastTickUs;
        _lastTickUs         = nowUs;
        _tickAccUs += dtUs;

        const uint32_t tickPeriodUs =
            (info.tickHz > 0) ? (1000000u / info.tickHz) : 0;
        if (tickPeriodUs == 0 || _tickAccUs >= tickPeriodUs) {
            const uint32_t elapsed = _tickAccUs;
            _tickAccUs             = 0;
            _app->onTick(elapsed);
        }

        const uint32_t drawPeriodMs = (info.drawHz > 0) ? (1000u / info.drawHz) : 33;
        if (_backlight != Backlight::Blank && !drawingSuspended() &&
            nowMs - _lastDrawMs >= drawPeriodMs) {
            _lastDrawMs = nowMs;
            render(nowMs);
        }
    }

    processPending();

    // Yield so Wi-Fi, USB-CDC and the watchdog get serviced.
    delay(1);
}

}  // namespace sd
