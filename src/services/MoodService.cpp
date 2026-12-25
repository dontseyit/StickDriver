#include "services/MoodService.h"

#include <Arduino.h>

namespace sd {

// idleSec() counts from begin(), then from the last press or noteUse().
void MoodService::begin() { _lastInputMs = millis(); }

void MoodService::noteUse() { _lastInputMs = millis(); }

void MoodService::noteInput(const InputEvent& ev) {
    (void)ev;
    _lastInputMs = millis();
}

uint32_t MoodService::idleSec() const { return (millis() - _lastInputMs) / 1000u; }

}  // namespace sd
