#pragma once
// -----------------------------------------------------------------------------
//  Hardware capabilities.
//
//  Each app declares the peripherals it needs, and ServiceHub arbitrates
//  between apps in one place. Some StickS3 peripherals conflict. The
//  microphone and the speaker amplifier share clock lines, and PORT.A needs
//  EXT_5V switched on after M5Unified switches it off.
//
//  To add a peripheral, add a bit here, a case in ServiceHub::acquire() and
//  release(), and any conflict rule to expandImplied() below.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

enum class Cap : uint32_t {
    None     = 0,
    Display  = 1u << 0,
    Imu      = 1u << 1,
    Speaker  = 1u << 2,
    Mic      = 1u << 3,
    Ext5V    = 1u << 4,  ///< power on the Grove / Hat rails (implied by PORT.A)
    PortA    = 1u << 5,  ///< external I2C on G9/G10
    WiFi     = 1u << 6,
    Ble      = 1u << 7,
    Ir       = 1u << 8,  ///< infrared LED G46 and receiver G42 (implies EXT_5V)
    Gps      = 1u << 9,  ///< GPS unit on PORT.A as UART (implies EXT_5V, excludes PortA)
    RfPack   = 1u << 10, ///< CC1101 and nRF24 board on the Hat2 SPI pins G1 to G8
};

using CapMask = uint32_t;

constexpr CapMask operator|(Cap a, Cap b) {
    return static_cast<CapMask>(a) | static_cast<CapMask>(b);
}
constexpr CapMask operator|(CapMask a, Cap b) { return a | static_cast<CapMask>(b); }
constexpr CapMask caps(Cap a) { return static_cast<CapMask>(a); }

inline CapMask& operator|=(CapMask& a, Cap b) { return a = a | b; }

constexpr bool has(CapMask m, Cap c) {
    return (m & static_cast<CapMask>(c)) != 0;
}

/// Applies the board's conflict rules to a requested mask. It adds implied bits
/// and clears bits that conflict with the request.
///
/// It is a pure function that starts or stops no hardware, so test/test_caps
/// runs it on the host. The hub reads `libraryMode` from
/// services/SystemSettings.h and passes it in.
CapMask expandImplied(CapMask want, bool libraryMode);

}  // namespace sd
