#pragma once
// -----------------------------------------------------------------------------
//  PortService scans and tests the I2C bus on PORT.A, the HY2.0-4P connector.
//
//  The pinout is black GND, red 5V, yellow G10, white G9. M5Unified maps
//  M5.Ex_I2C to G10 and G9. The pin numbers below serve only checkWiring() and
//  recover(), which drive the lines directly.
//
//  The 5V pin is the EXT_5V rail, and M5Unified switches it off at boot.
//  Cap::PortA therefore implies Cap::Ext5V. An unpowered module cannot answer
//  or pull the bus up, so a scan would wrongly report an empty port.
//
//  This service finds devices and checks the wiring. Apps and sensor drivers
//  interpret what the devices report.
// -----------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

namespace m5 { class I2C_Class; }

namespace sd {

class PortService {
public:
    /// PORT.A signal pins. Yellow is the clock, white the data.
    static constexpr int kSclPin = 10;
    static constexpr int kSdaPin = 9;

    /// M5Unified's scanner notes that probing addresses 0-7 can hang the
    /// ESP32-S3. I2C reserves those addresses anyway.
    static constexpr uint8_t kFirstAddr = 0x08;
    static constexpr uint8_t kLastAddr  = 0x77;

    /// The internal bus carries the IMU and the PMIC. Scan it to confirm the
    /// scanner works when PORT.A shows no devices.
    enum class Bus : uint8_t { PortA, Internal };

    bool begin();
    void end();
    bool ready() const { return _on; }

    void selectBus(Bus b);
    Bus  bus() const { return _bus; }
    bool external() const { return _bus == Bus::PortA; }

    uint32_t clockHz() const { return _hz; }
    void     setClockHz(uint32_t hz) { _hz = hz; }

    // -- wiring ---------------------------------------------------------------
    /// The state of one line while nobody drives it.
    ///   Idle:     an external pull-up holds it high, so a module is present.
    ///   Floating: nothing holds it either way, so the port is empty.
    ///   Held:     a short or a device hung mid-transfer holds it low.
    enum class Line : uint8_t { Idle, Floating, Held, Unknown };
    struct Wiring { Line sda = Line::Unknown; Line scl = Line::Unknown; };

    /// Works on PORT.A only. On the internal bus it returns Unknown for both
    /// lines and leaves the IMU and PMIC undisturbed.
    Wiring checkWiring();

    /// Sends up to nine clock pulses and a stop condition to release a device
    /// that holds SDA low. Returns true if SDA is high afterwards.
    bool recover();

    // -- traffic --------------------------------------------------------------
    bool probe(uint8_t addr);
    bool readReg(uint8_t addr, uint8_t reg, uint8_t& out);
    /// Reads with no register phase, for devices without a register map.
    bool readRaw(uint8_t addr, uint8_t* buf, size_t len);

    // The two writes below are for sensor drivers that have identified their
    // part. Code that explores an unknown bus uses probe() and the reads only.
    // A write to an unknown register can give a module a new I2C address that
    // persists across power cycles.
    bool writeReg(uint8_t addr, uint8_t reg, uint8_t val);
    /// Sends bytes with no register phase, for command-based parts such as
    /// every Sensirion device.
    bool command(uint8_t addr, const uint8_t* bytes, size_t len);

    /// Devices commonly found at an address, or nullptr. Show the result as a
    /// guess. Several parts share each address, and only a reply that matches
    /// the datasheet identifies one.
    static const char* candidates(uint8_t addr);

private:
    m5::I2C_Class& i2c() const;
    Line           sampleLine(int pin) const;

    Bus      _bus = Bus::PortA;
    uint32_t _hz  = 100000;
    bool     _on  = false;
};

}  // namespace sd
