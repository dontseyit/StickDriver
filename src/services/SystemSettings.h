#pragma once
// -----------------------------------------------------------------------------
//  SystemSettings stores the device-wide preferences that every app obeys.
//
//  Each app keeps its own settings under its AppInfo::id. Device-wide
//  preferences live in a separate namespace, so removing an app never removes
//  them. ServiceHub loads them once at boot, before any app requests hardware.
//
//  Library Mode turns off every sound in every app. ServiceHub enforces it by
//  removing Cap::Speaker from every request, so the amplifier stays unpowered.
//
//  To add a preference, add a field, a key and a row on SYSTEM's SETTINGS page.
//  The panel settings live here because every app shares the panel.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

class SystemSettings {
public:
    static SystemSettings& instance();

    /// Loads every preference. ServiceHub::begin() calls it once, before the
    /// first capability request.
    void begin();

    /// Every sound off, everywhere, until switched back.
    bool libraryMode() const { return _libraryMode; }
    /// Takes effect on the next capability request and survives a reboot.
    void setLibraryMode(bool on);

    // -- the panel ------------------------------------------------------------
    //  Four numbers control the panel. They set the brightness, the idle time
    //  before it dims, the idle time before it goes dark, and how far it dims.
    //  The dim level is a percentage of the brightness, so lowering the
    //  brightness lowers both.

    /// The brightness steps SCREEN cycles through with one button, lowest
    /// first.
    static constexpr uint8_t kBrightSteps[] = {20, 40, 60, 80, 100};
    /// Idle seconds before the panel goes dark; kNeverSleep keeps it lit.
    static constexpr uint16_t kSleepSteps[] = {30, 60, 120, 900, 0xFFFF};
    /// Idle seconds before it dims.
    static constexpr uint16_t kDimSteps[] = {10, 30, 60};
    /// How much brightness the dim takes away, as a percentage of it.
    static constexpr uint8_t kDimBySteps[] = {10, 50, 80};

    static constexpr uint16_t kNeverSleep = 0xFFFF;

    /// Panel brightness as the percentage SCREEN shows. It is stored as a
    /// percentage, so the chosen value reads back unchanged.
    uint8_t brightnessPct() const { return _brightnessPct; }
    /// Rounds to the nearest step. The lowest step is above zero, because a
    /// dark panel looks like a dead device.
    void setBrightnessPct(uint8_t pct);
    /// The same brightness on the 0-255 scale M5.Display.setBrightness() takes.
    uint8_t brightness() const;

    /// Seconds without a press or a pick-up before the panel dims. An app may
    /// still name its own; see AppInfo::dimAfterSec.
    uint16_t dimAfterSec() const { return _dimAfterSec; }
    void setDimAfterSec(uint16_t sec);

    /// Seconds before the panel goes dark. If this is not later than the dim
    /// delay, the panel skips the dim and goes straight to dark.
    uint16_t sleepAfterSec() const { return _sleepAfterSec; }
    void setSleepAfterSec(uint16_t sec);

    /// What the dim takes away, as a percentage of the brightness. 80 means the
    /// panel drops to a fifth of whatever it was running at.
    uint8_t dimByPct() const { return _dimByPct; }
    void setDimByPct(uint8_t pct);
    /// The brightness a dimmed panel runs at, at least 1. Zero would turn the
    /// panel dark.
    uint8_t dimBrightness() const;

private:
    SystemSettings() = default;

    bool     _libraryMode  = false;
    uint8_t  _brightnessPct = 40;
    uint16_t _dimAfterSec   = 30;
    uint16_t _sleepAfterSec = 120;
    uint8_t  _dimByPct      = 80;
};

inline SystemSettings& systemSettings() { return SystemSettings::instance(); }

}  // namespace sd
