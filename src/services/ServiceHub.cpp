#include "services/ServiceHub.h"

#include "services/Calibration.h"
#include "services/SystemSettings.h"

#include "core/Log.h"

#include <M5Unified.h>

namespace sd {
namespace {
constexpr int kIrLedPin = 46;
}  // namespace

ServiceHub& ServiceHub::instance() {
    static ServiceHub hub;
    return hub;
}

void ServiceHub::begin() {
    // Load calibrations first, because sensor readers use them.
    Calibration::instance().begin();
    // Load system settings before the first app starts. expandImplied() reads
    // them on every request.
    SystemSettings::instance().begin();

    _input.begin();
    _power.begin();
    // Switch the amplifier off explicitly. `_active = 0` means nothing is
    // acquired, but the amplifier enable is a latched PMIC bit that survives a
    // reset. See AudioService::forceOff().
    _audio.forceOff();
    _active = 0;
    // M5Unified leaves G46, the infrared LED, driven high on this board. The LED
    // then glows steadily whenever EXT_5V is up, so start it low.
    pinMode(kIrLedPin, OUTPUT);
    digitalWrite(kIrLedPin, LOW);

    // Start thermal before mood, which reads its estimate. Thermal has no
    // capability, because its three sensors are readable in any state.
    _thermal.begin();

    // Start mood last, because it reads the battery level at startup. It owns
    // no hardware, so it has no capability.
    _mood.begin();
}

void ServiceHub::acquire(Cap c) {
    switch (c) {
        case Cap::Imu:     _imu.begin(); break;
        case Cap::Ext5V:   _power.acquireExt5V(); break;
        case Cap::Speaker: _audio.begin(); break;
        case Cap::Mic:     _mic.begin(_mic.sampleRate(), _mic.magnification()); break;
        case Cap::PortA:   _port.begin(); break;
        case Cap::WiFi:    _radio.beginWifi(); break;
        case Cap::Ble:     _radio.beginBle(); break;
        // The receiver needs the amplifier off. forceOff() also clears an
        // amplifier left on by a failed begin(), which _audio.end() skips. The
        // app owns the RMT channels.
        case Cap::Ir:      _audio.forceOff(); break;
        default: break;  // Display is always on; radios arrive with their apps
    }
}

void ServiceHub::release(Cap c) {
    switch (c) {
        case Cap::Imu:     _imu.end(); break;
        case Cap::Ext5V:   _power.releaseExt5V(); break;
        case Cap::Speaker: _audio.end(); break;
        case Cap::Mic:     _mic.end(); break;
        case Cap::PortA:   _port.end(); break;
        case Cap::WiFi:
        case Cap::Ble:     _radio.end(); break;
        default: break;
    }
}

void ServiceHub::applyCaps(CapMask want) {
    want = expandImplied(want, systemSettings().libraryMode());
    if (want == _active) return;

    const CapMask added   = want & ~_active;
    const CapMask removed = _active & ~want;

    // Release before acquiring. The mic/speaker rule holds only when the
    // conflicting peripheral is freed first.
    for (uint32_t bit = 0; bit < 32; ++bit) {
        const CapMask m = 1u << bit;
        if ((removed & m) && m != caps(Cap::Ext5V)) release(static_cast<Cap>(m));
    }
    // Raise the 5V rail before every other acquire and drop it after every
    // other release. Bit order differs from dependency order, and a PORT.A
    // module addressed before its supply is up answers no scan.
    if (added & caps(Cap::Ext5V)) acquire(Cap::Ext5V);
    for (uint32_t bit = 0; bit < 32; ++bit) {
        const CapMask m = 1u << bit;
        if ((added & m) && m != caps(Cap::Ext5V)) acquire(static_cast<Cap>(m));
    }
    if (removed & caps(Cap::Ext5V)) release(Cap::Ext5V);

    _active = want;
    SD_LOGD("hub", "caps now 0x%02x", static_cast<unsigned>(_active));
}

}  // namespace sd
