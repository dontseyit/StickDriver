#include "core/Caps.h"

namespace sd {

// -----------------------------------------------------------------------------
//  Rules that turn a requested mask into a coherent hardware state.
// -----------------------------------------------------------------------------
CapMask expandImplied(CapMask want, bool libraryMode) {
    // The PORT.A 5V pin sits on the EXT_5V rail.
    if (has(want, Cap::PortA)) want |= Cap::Ext5V;

    // The GPS unit runs on the same rail and the same two wires as the I2C
    // bus, G9 and G10, as a UART. The UART wins.
    if (has(want, Cap::Gps)) {
        want |= Cap::Ext5V;
        want &= ~caps(Cap::PortA);
    }

    // The infrared LED and receiver sit on the EXT_5V rail, and the receiver
    // reads nothing while the speaker amplifier is powered.
    if (has(want, Cap::Ir)) {
        want |= Cap::Ext5V;
        want &= ~caps(Cap::Speaker);
    }

    // Mic and speaker cannot run together, and the failure is silent. They use
    // different I2S ports (mic on 1, speaker on 0) but share BCLK G17, WS G15
    // and MCLK G18, so both as master would drive the same clock lines.
    // M5Unified's two ES8311 callbacks also conflict. The speaker writes clock
    // manager 0x01 = 0xB5 and the mic writes 0xBA. The mic's disable path
    // writes 0x00 = 0x00, a full codec power-down. The mic wins.
    if (has(want, Cap::Mic)) want &= ~caps(Cap::Speaker);

    // Library Mode removes the speaker from every request, so clear the bit
    // here. If acquire() failed silently instead, _active would mark the speaker
    // acquired, and switching the mode off would not start it.
    if (libraryMode) want &= ~caps(Cap::Speaker);

    // WiFi and BLE share one 2.4 GHz front end. Running both time-slices the
    // radio and halves each one's update rate. WiFi wins.
    if (has(want, Cap::WiFi)) want &= ~caps(Cap::Ble);

    return want;
}

}  // namespace sd
