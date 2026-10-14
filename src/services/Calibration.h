#pragma once
// -----------------------------------------------------------------------------
//  Calibration stores the constants a person measures against a reference.
//
//  A calibration needs a reference the device does not have, such as a sound
//  level meter, a thermometer or a known angle. A person takes a reading and
//  enters the answer once. Every app that needs an absolute reading from that
//  sensor reads it here.
//
//  Keep values the device learns by itself (the thermal plateau, the room
//  references) with the code that learns them, outside this store.
//
//  To add a calibration, add a row to the table in Calibration.cpp and an entry
//  in CalId. Consumers read value(), and the code that performs it calls set().
//  The CALIBRATION app lists it without changes.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

enum class CalId : uint8_t {
    /// dBFS to dB SPL offset for the built-in microphone. Set it against a
    /// sound level meter; a phone meter app is close enough.
    MicOffsetDb,
    // The NVS key "thermc" belonged to a retired thermometer trim. Give new
    // calibrations other keys, because devices may still hold degrees under it.
    Count,
};

constexpr int kCalCount = static_cast<int>(CalId::Count);

struct CalSpec {
    /// NVS key. Keep it unchanged once shipped, because stored measurements
    /// live under it.
    const char* key;
    const char* name;      ///< "microphone"
    const char* part;      ///< "ES8311"
    const char* quantity;  ///< what the number converts
    const char* unit;
    /// Value in use until someone measures it. Pick one that gives a plausible
    /// uncalibrated reading.
    float nominal;
    float lo, hi;
    /// Step for adjusting it in the CALIBRATION app, or 0 when setting it needs
    /// a live instrument reading.
    float step;
    /// Where to perform it when the CALIBRATION app cannot.
    const char* where;
};

class Calibration {
public:
    static Calibration& instance();

    /// Loads every value and migrates values from older stores.
    /// ServiceHub::begin() calls it once, before any reader.
    void begin();

    const CalSpec& spec(CalId id) const;

    /// The measured value, or the nominal when nobody has measured it.
    float value(CalId id) const;
    /// True when value() is a measurement, false when it is the nominal.
    bool measured(CalId id) const;

    void set(CalId id, float v);
    void clear(CalId id);
    /// Adjusts by whole steps, clamped, and marks the value measured.
    void nudge(CalId id, int steps);

    /// Number of measured calibrations.
    int measuredCount() const;

private:
    Calibration() = default;

    void load();
    void migrate();
    void save(CalId id);

    float _value[kCalCount]{};
    bool  _set[kCalCount]{};
    bool  _ready = false;
};

inline Calibration& calibration() { return Calibration::instance(); }

/// Converts dBFS to dB SPL with the current microphone calibration.
float micSpl(float dbfs);
/// True when the microphone offset was measured. When false, label micSpl()
/// readings as estimates.
bool micCalibrated();

}  // namespace sd
