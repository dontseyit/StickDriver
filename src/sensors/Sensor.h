#pragma once
// -----------------------------------------------------------------------------
//  Sensor: the drivers for parts on PORT.A, and their registry.
//
//  A driver registers itself the way an app does, in one file with no central
//  list to edit. SENSORS reads whatever is on the port and shows one page per
//  driver whose part answered. A launcher entry per part would list thirty
//  parts with twenty-nine of them unplugged.
//
//  An I2C address alone does not identify a part: 0x68 is an accelerometer on
//  one module and a clock on the next. A part with an identity register proves
//  what it is. identify() reads that register where the part has one, and
//  SensorInfo::hasId tells the caller which kind of match it got. The screen
//  can then say "this is a QMP6988", or "something is at 0x44 and an SHT3x
//  lives there".
//
//  To add a sensor, write one .cpp: a SensorInfo, a class derived from
//  SensorDriver, and a closing SD_REGISTER_SENSOR. Put the arithmetic in
//  mathx/SensorMath and test it on the host. A wrong register fails visibly,
//  and a wrong conversion produces a plausible number.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

class PortService;

namespace sensors {

/// One value a sensor produces, ready to draw.
struct Reading {
    const char* label    = "";
    float       value    = 0.0f;
    const char* unit     = "";
    uint8_t     decimals = 1;
};

constexpr int kMaxReadings = 3;
constexpr int kMaxAddrs    = 2;

struct SensorInfo {
    const char* name = "";                ///< the part, e.g. "QMP6988"
    const char* what = "";                ///< what it measures, in words
    uint8_t     addr[kMaxAddrs]{};        ///< addresses it may appear on, 0 ends
    bool        hasId = false;            ///< has an identity register
    uint8_t     idReg = 0;
    uint8_t     idVal = 0;
};

class SensorDriver {
public:
    virtual ~SensorDriver() = default;

    /// Configure the part. Called once, after identification.
    virtual bool begin(PortService& port, uint8_t addr) = 0;

    /// Advances the driver's state. Called at the app's tick rate. A driver
    /// that must wait between a command and its read keeps the wait in its own
    /// state and returns.
    virtual void poll(PortService& port, uint32_t nowMs) = 0;

    /// The latest values. Returns how many were written.
    virtual int readings(Reading* out, int max) const = 0;

    /// False until a sample has arrived intact. A driver that can check its
    /// transfer, by CRC or status bit, returns false here when the check fails.
    virtual bool valid() const = 0;

    const SensorInfo& info() const { return *_info; }
    uint8_t           addr() const { return _addr; }

protected:
    uint8_t _addr = 0;

private:
    friend class SensorRegistry;
    const SensorInfo* _info = nullptr;
};

using SensorFactory = SensorDriver* (*)();

struct SensorEntry {
    const SensorInfo* info    = nullptr;
    SensorFactory     factory = nullptr;
};

class SensorRegistry {
public:
    static constexpr int kMaxSensors = 32;

    static SensorRegistry& instance();

    /// Registers a part, and returns false when the registry is full. A null
    /// factory registers an identity without a driver: the part can be
    /// recognised but not read.
    bool add(const SensorInfo& info, SensorFactory factory);

    int                count() const { return _count; }
    const SensorEntry& at(int i) const { return _entries[i]; }

    /// Returns the entry that claims `addr`, or nullptr. Where the part has an
    /// identity register, the value is read and must match, so a device that
    /// only shares the address is not mistaken for it. Entries with an
    /// identity register are tried before the others.
    const SensorEntry* identify(PortService& port, uint8_t addr) const;

    /// Builds the entry's driver and sets its info and address. Returns
    /// nullptr for an entry with no factory.
    SensorDriver* create(const SensorEntry& entry, uint8_t addr) const;

private:
    SensorRegistry() = default;

    SensorEntry _entries[kMaxSensors]{};
    int         _count = 0;
};

struct SensorRegistrar {
    SensorRegistrar(const SensorInfo& info, SensorFactory factory);
};

/// Place at the bottom of a driver's .cpp, next to its `kInfo`.
#define SD_REGISTER_SENSOR(Class, INFO)                                     \
    static ::sd::sensors::SensorDriver* Class##_factory() {                 \
        return new Class();                                                 \
    }                                                                       \
    static const ::sd::sensors::SensorRegistrar Class##_registrar{          \
        (INFO), Class##_factory};

}  // namespace sensors
}  // namespace sd
