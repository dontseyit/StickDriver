#pragma once
// -----------------------------------------------------------------------------
//  MoodService: the base's idle timer.
//
//  Keeps the time since the last press or the last noteUse(). AppManager dims
//  the panel from idleSec(), and nothing else reads this service.
//
//  AppManager also reports each app start and stop. Those calls do nothing
//  here. Keep their signatures, so a service that models how the device is used
//  installs by replacing this file.
// -----------------------------------------------------------------------------
#include "core/Event.h"

#include <cstdint>

namespace sd {

class MoodService {
public:
    void begin();

    void tick(uint32_t nowMs) { (void)nowMs; }

    void noteInput(const InputEvent& ev);
    /// Restarts the idle clock for use without a press, such as a game steered
    /// by tilting.
    void noteUse();
    void noteAppStart(const char* id, const char* title) { (void)id; (void)title; }
    void noteAppStop() {}
    void holdSaves(bool on) { (void)on; }

    /// Seconds since the last input. The panel's dim timer reads this.
    uint32_t idleSec() const;

private:
    uint32_t _lastInputMs = 0;
};

}  // namespace sd
