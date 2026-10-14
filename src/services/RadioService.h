#pragma once
// -----------------------------------------------------------------------------
//  RadioService scans 2.4 GHz WiFi and BLE and streams RSSI from one target.
//
//  It reads RSSI from other devices in two ways:
//
//    WiFi   Scan for access points, then lock the radio to one channel in
//           promiscuous mode and count every frame from a chosen BSSID. Beacons
//           alone give about 10 readings a second, and a busy AP far more.
//           Repeated scanning gives far fewer, because it spends most of its
//           time on other channels.
//
//    BLE    Scan advertisements passively. Trackers, tags, bands and
//           headphones advertise at a rate they choose, typically 0.5 to 10 Hz.
//
//  Run one at a time. Both share one 2.4 GHz front end, and running both
//  halves each one's update rate.
//
//  beginAp() puts the same radio into soft-AP mode so a phone can join the
//  device directly. Cap::WiFi acquires and releases this class, so the access
//  point stops when its app closes. Scans and hunts stay off while it is up.
// -----------------------------------------------------------------------------
#include <esp_wifi_types.h>

#include <atomic>
#include <cstddef>
#include <cstdint>

/// Forward-declared to keep the large Bluetooth headers out of every file that
/// includes this one.
class BLEAdvertisedDevice;

namespace sd {

void radioPromiscuousCb(void* buf, wifi_promiscuous_pkt_type_t type);
void radioCsiCb(void* ctx, wifi_csi_info_t* info);

/// One packet's channel state information, copied out of the driver's buffer.
///
/// 384 bytes covers every layout up to 40 MHz HT without STBC. The 612-byte
/// STBC layout is truncated. The metric only compares a capture with the one
/// before it, so the truncation does no harm.
struct CsiFrame {
    static constexpr int kMaxBytes = 384;

    int8_t   data[kMaxBytes]{};
    uint16_t len              = 0;
    bool     firstWordInvalid = false;
    int8_t   rssi             = -127;
    uint32_t atMs             = 0;
};

/// Counts of the Bluetooth population, kept alongside the target list.
///
/// The target list stops at kMaxTargets. The census counts further: distinct
/// devices up to kSlots, their strongest levels, how many used rotating private
/// addresses, how many announced a name, and a tally per company identifier.
///
/// It stores no addresses. A 16-bit fingerprint of each address, which itself
/// rotates every 15 minutes, keeps one phone from being counted many times. The
/// fingerprint stays in RAM. Keep addresses out of this struct, because a list
/// of them records the people nearby.
///
/// The Bluetooth host task writes it and the main loop reads it without a lock.
/// A mid-scan read is safe because each device's level is stored before its
/// slot is claimed, and it can lag by a device or two. Take the final capture
/// after scanBleStop(), when no writer remains.
struct BleCensus {
    static constexpr int kSlots   = 256;
    static constexpr int kVendors = 24;

    uint32_t adverts     = 0;  ///< advertisements seen, repeats included
    uint16_t devices     = 0;  ///< distinct, by fingerprint
    uint16_t rpa         = 0;  ///< of those, rotating private addresses
    uint16_t named       = 0;  ///< of those, that announced a name
    uint16_t vendorCount = 0;

    uint16_t vendorId[kVendors]{};
    uint16_t vendorHits[kVendors]{};

    uint16_t fp[kSlots]{};    ///< 0 is an empty slot
    int8_t   best[kSlots]{};  ///< strongest level heard from that device

    /// True when more than kSlots devices answered. `devices` is then a lower
    /// bound, and the display must show it as one.
    bool full = false;
};

struct RadioTarget {
    uint8_t mac[6]{};
    char    name[24]{};
    int8_t  rssi    = -127;
    uint8_t channel = 0;
    bool    isBle   = false;
    bool    open    = false;  ///< WiFi only: unencrypted
    /// WiFi only. Marks an extra SSID that shares another radio's transmitter.
    /// That transmitter sends no frames under this address, so a hunt on it
    /// hears nothing; see mathx/RadioPrint.h. The scan sets this for every app.
    bool    virtualBss = false;
};

class RadioService {
public:
    static constexpr int kMaxTargets = 24;

    // -- lifecycle -----------------------------------------------------------
    bool beginWifi();
    bool beginBle();

    /// Brings up an access point with no uplink.
    ///
    /// WPA2 needs a `pass` of at least eight characters. A shorter one opens
    /// the network, and the log line says OPEN. The caller picks the channel
    /// so the screen can show it next to the name.
    bool beginAp(const char* ssid, const char* pass, uint8_t channel = 6);
    void end();

    bool wifiUp() const { return _wifi; }
    bool bleUp() const  { return _ble; }
    bool apUp() const   { return _ap; }

    /// Number of associated stations. It tells "the phone has not joined" apart
    /// from "the phone joined and the page does not load".
    int apClients() const;
    /// IP address that serves the page, for the screen. Empty until the access
    /// point is up.
    const char* apAddress() const { return _apIp; }

    // -- discovery -----------------------------------------------------------
    /// Blocking WiFi scan across all channels. Returns the number found.
    int scanWifi(uint32_t msPerChannel = 120);

    /// Starts the same scan without blocking. A full 2.4 GHz sweep takes over a
    /// second, and scanWifi() freezes the screen and buttons for that time.
    bool scanWifiStart(uint32_t msPerChannel = 120);
    /// True on the poll where a scan finished and the target list was refreshed.
    bool scanWifiPoll();
    bool scanBusy() const { return _asyncScan; }

    /// Starts (or restarts) a BLE passive scan that runs in the background.
    void scanBleStart();

    /// The population heard since the last resetBleCensus().
    const BleCensus& bleCensus() const { return _census; }
    void             resetBleCensus();

    /// Longest allowed Bluetooth scan.
    ///
    /// The framework's scanner caches every device it sees without limit and
    /// appends the payload of each repeated advertisement. Heap use and
    /// per-advertisement work both grow with scan length, and restarting the
    /// scan frees them. A capture needs a few seconds.
    static constexpr uint32_t kBleCensusMaxMs = 15000;
    void scanBleStop();

    int                count() const { return _count; }
    const RadioTarget& at(int i) const { return _targets[i]; }
    void               clearTargets();

    // -- hunting -------------------------------------------------------------
    /// Locks the WiFi radio to `channel` and counts frames from `bssid`.
    bool huntWifi(const uint8_t* bssid, uint8_t channel);
    void huntStop();

    /// Pops one RSSI sample captured since the last call. Returns false when
    /// the queue is empty. The driver task fills a lock-free single-producer,
    /// single-consumer ring.
    bool popSample(int& rssiDbm, uint32_t& atMs);

    /// BLE hunting reads from the same queue; the scan callback fills it.
    void huntBle(const uint8_t* mac);

    // -- channel state information -------------------------------------------
    /// Parks on `channel` in sniffer mode and collects CSI from `bssid`.
    ///
    /// Espressif recommends sniffer mode for CSI. A sniffer receives every
    /// beacon on the channel, about ten a second from a fixed transmitter, and
    /// needs no credentials. A station receives nothing while disconnected.
    bool beginCsi(const uint8_t* bssid, uint8_t channel);
    void endCsi();
    bool csiUp() const { return _csi.load(std::memory_order_acquire); }

    /// Pops the oldest captured frame. Returns false when none is waiting.
    bool popCsi(CsiFrame& out);

    /// Frames dropped because the consumer did not collect them in time. Show
    /// this count, because a detector that misses an unknown share of the
    /// traffic gives misleading results.
    uint32_t csiDropped() const { return _csiDropped.load(std::memory_order_relaxed); }

private:
    friend void radioPromiscuousCb(void* buf, wifi_promiscuous_pkt_type_t type);
    friend void radioCsiCb(void* ctx, wifi_csi_info_t* info);
    friend class RadioBleCallbacks;

    /// Stops all radio activity without powering the radio down.
    ///
    /// Mode switches call this instead of end(). WiFi.mode() calls
    /// espWiFiStop() only on the way to WIFI_OFF, and the next mode()
    /// re-initialises the driver. So OFF then AP delivers AP_START while the
    /// stop is still settling. The handler then fails with
    /// ESP_ERR_WIFI_STOP_STATE before esp_netif_action_start(), and the network
    /// appears with no interface. A direct switch from STA to AP never stops
    /// the driver.
    void quiesce();

    void pushSample(int rssi, uint32_t atMs);
    /// Copies a finished WiFi scan into the target list, for both scan paths.
    void takeScanResults(int found);
    int  findOrAdd(const uint8_t* mac);
    void censusAdd(const uint8_t* mac, uint8_t addrType, BLEAdvertisedDevice& dev);
    void countVendor(uint16_t company);

    // -------------------------------------------------------------------------
    //  Two lock-free rings and their memory ordering
    //
    //  Each ring's producer is a driver callback on the WiFi or Bluetooth task,
    //  and its consumer is the app loop. On the dual-core S3 they can run on
    //  different cores. `volatile` gives no ordering, so a slot written before
    //  its index can become visible after it. The consumer would then read
    //  stale data, and stale CSI looks like a still room.
    //
    //  The side that writes an index stores it with release, and the other
    //  side loads it with acquire:
    //
    //    producer: fill the slot, then STORE its index with release
    //    consumer: ACQUIRE that index, then read the slot
    //
    //  The fill then happens-before the read. Each index has one writer, and
    //  that side reads its own index with relaxed. On this target both compile
    //  to a plain 32-bit load or store plus a barrier.
    //
    //  Use atomic loads and stores only. Avoid fetch_add, exchange and
    //  compare_exchange. The Arduino build passes -mdisable-hardware-atomics,
    //  so any read-modify-write becomes a libatomic call that disables
    //  interrupts. That takes a global critical section inside a driver
    //  callback, and the compiler gives no warning. Every index and counter
    //  here has a single writer.
    //
    //  `_hunting`, `_csi` and `_scanning` gate the producers. Each is stored
    //  with release after its ring is reset, and that store publishes the reset.
    // -------------------------------------------------------------------------
    static constexpr int kQueue = 64;
    struct Sample { int16_t rssi; uint32_t atMs; };

    std::atomic<uint32_t> _head{0};   ///< written by the producer only
    std::atomic<uint32_t> _tail{0};   ///< written by the consumer only
    Sample                _queue[kQueue]{};

    RadioTarget _targets[kMaxTargets]{};
    int         _count = 0;

    /// Lives as long as the service, although only scans use it. Another task
    /// writes it, so a shorter lifetime risks a use-after-free.
    BleCensus _census{};

    // The CSI callback runs in the WiFi task. Keep it to a copy, because longer
    // work there stalls the driver.
    static constexpr int kCsiQueue = 4;
    CsiFrame              _csiQueue[kCsiQueue]{};
    std::atomic<uint32_t> _csiHead{0};      ///< written by the producer only
    std::atomic<uint32_t> _csiTail{0};      ///< written by the consumer only
    /// The producer writes it and the display reads it. No other data depends
    /// on it, so relaxed ordering is enough.
    std::atomic<uint32_t> _csiDropped{0};
    std::atomic<bool>     _csi{false};

    uint8_t           _huntMac[6]{};
    std::atomic<bool> _hunting{false};
    bool              _wifi    = false;
    bool              _ble     = false;
    bool              _ap      = false;
    char              _apIp[16]{};
    std::atomic<bool> _scanning{false};
    bool              _asyncScan = false;
};

}  // namespace sd
