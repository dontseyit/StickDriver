#pragma once
// -----------------------------------------------------------------------------
//  ServiceHub owns the shared hardware and switches it on and off per app.
//
//  Apps declare the capabilities they need in their AppInfo. The AppManager
//  passes that mask here before onStart() and clears it after onStop().
//  applyCaps() holds all the board-specific sequencing:
//
//    * The microphone cannot record while the speaker amplifier is powered, so
//      requesting Mic stops the speaker.
//    * PORT.A's 5V pin is the EXT_5V rail, and M5Unified switches it off at
//      boot. Requesting PortA raises the rail, because an unpowered module
//      cannot answer a scan.
//    * The infrared receiver reads nothing while the speaker amplifier is
//      powered, and the infrared pair runs on EXT_5V. Requesting Ir stops the
//      speaker and raises the rail.
//    * The GPS unit uses PORT.A's two wires as a UART. Requesting Gps raises
//      the rail and closes the I2C bus. The app owns the UART.
//    * WiFi and BLE share one 2.4 GHz front end, so requesting WiFi stops BLE.
//    * While Library Mode (the silence switch on SYSTEM) is on, every request
//      loses the speaker.
// -----------------------------------------------------------------------------
#include "core/Caps.h"
#include "services/AudioService.h"
#include "services/ImuService.h"
#include "services/MicService.h"
#include "services/MoodService.h"
#include "services/PortService.h"
#include "services/RadioService.h"
#include "services/ThermalService.h"
#include "services/InputService.h"
#include "services/PowerService.h"

namespace sd {

class ServiceHub {
public:
    static ServiceHub& instance();

    void begin();

    /// Brings the acquired set to `want` plus the capabilities it implies.
    void applyCaps(CapMask want);
    CapMask activeCaps() const { return _active; }

    InputService& input() { return _input; }
    ImuService&   imu()   { return _imu; }
    PowerService& power() { return _power; }
    AudioService& audio() { return _audio; }
    MicService&   mic()   { return _mic; }
    MoodService&  mood()  { return _mood; }
    RadioService& radio() { return _radio; }
    PortService&  port()  { return _port; }
    ThermalService& thermal() { return _thermal; }

private:
    ServiceHub() = default;

    void acquire(Cap c);
    void release(Cap c);

    InputService _input;
    ImuService   _imu;
    PowerService _power;
    AudioService _audio;
    MicService   _mic;
    MoodService  _mood;
    RadioService _radio;
    PortService  _port;
    ThermalService _thermal;
    CapMask      _active = 0;
};

inline ServiceHub& services() { return ServiceHub::instance(); }

}  // namespace sd
