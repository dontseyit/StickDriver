#pragma once
// -----------------------------------------------------------------------------
//  PowerService reads the battery and charge state and switches the EXT_5V rail.
//
//  M5Unified leaves EXT_5V off at boot. That also leaves the Grove and Hat
//  rails unpowered, including PORT.A's 5V pin. The capability system switches
//  the rail through the reference count here.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

class PowerService {
public:
    void begin();

    /// Cached values. refresh() reads the battery at most once a second,
    /// because battery reads are slow and noisy.
    int   percent() const { return _pct; }
    float volts() const   { return _mv / 1000.0f; }
    bool  charging() const { return _charging; }

    void refresh(uint32_t nowMs);

    /// Reference-counted. The rail switches off only when the last consumer
    /// releases it.
    void acquireExt5V();
    void releaseExt5V();
    bool ext5vOn() const { return _ext5vRefs > 0; }

    /// Voltage on the 5 V input, in volts. It shows whether an external supply
    /// is present. It does not measure the boost output.
    ///
    /// The PMIC's 5VINOUT sense is invalid while the boost is on, so on battery
    /// this reads near zero even when the boost works. This board has no way
    /// to measure whether the rail can carry a load.
    float ext5vInVolts();

    /// Whether the PMIC's 5 V boost is switched on.
    bool ext5vBoostOn();

private:
    int      _pct       = -1;
    int      _mv        = 0;
    bool     _charging  = false;
    uint32_t _lastMs    = 0;
    int      _ext5vRefs = 0;
};

}  // namespace sd
