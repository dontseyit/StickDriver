#pragma once
// -----------------------------------------------------------------------------
//  MoodService: the base's idle timer.
//
//  AppManager reports each press and each app start and stop, and apps report
//  use. The full firmware builds a mood model from these calls. This version
//  keeps only the time since the last press. AppManager dims the panel from
//  idleSec(), and nothing else reads this service.
//
//  Keep the signatures. Apps written for the full firmware then compile here
//  unchanged, and a fuller implementation installs by replacing this file.
// -----------------------------------------------------------------------------
#include "core/Event.h"

#include <cstdint>

namespace sd {

class MoodService {
public:
    void begin();

    void tick(uint32_t nowMs) { (void)nowMs; }

    void noteInput(const InputEvent& ev);
    void noteUse() {}
    void noteAppStart(const char* id, const char* title) { (void)id; (void)title; }
    void noteAppStop() {}
    void holdSaves(bool on) { (void)on; }

    /// Seconds since the last input. The panel's dim timer reads this.
    uint32_t idleSec() const;

private:
    uint32_t _lastInputMs = 0;
};

}  // namespace sd
