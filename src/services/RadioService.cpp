#include "services/RadioService.h"

#include "core/Log.h"

#include "mathx/RadioPrint.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>

#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>

#include <cstdio>
#include <cstring>

namespace sd {

namespace {
RadioService* g_radio = nullptr;

bool macEqual(const uint8_t* a, const uint8_t* b) {
    return std::memcmp(a, b, 6) == 0;
}

/// One-way 16-bit hash of an address, used only to count each device once. It
/// is never stored or shown.
uint16_t addrFingerprint(const uint8_t* mac) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < 6; ++i) {
        h ^= mac[i];
        h *= 16777619u;
    }
    const uint16_t f = static_cast<uint16_t>((h >> 16) ^ (h & 0xFFFFu));
    return f ? f : 1u;  // 0 marks an empty slot
}

/// Both Bluetooth hosts number address types the same way: 0 public, 1 random,
/// and 2 and 3 for the identity-resolved variants. The low bit therefore means
/// "random" in either host. Test the bit, because the enum names differ.
bool addrTypeIsRandom(uint8_t type) { return (type & 0x01u) != 0u; }

}  // namespace

// -----------------------------------------------------------------------------
//  The promiscuous receive callback runs in the WiFi driver's task. It only
//  filters by MAC and pushes a timestamped RSSI into the ring, and never blocks.
// -----------------------------------------------------------------------------
void radioPromiscuousCb(void* buf, wifi_promiscuous_pkt_type_t type) {
    // CSI installs this callback too and leaves _hunting false. Return before
    // any per-packet work when no hunt is running.
    if (!g_radio || !g_radio->_hunting.load(std::memory_order_acquire)) return;
    if (type != WIFI_PKT_MGMT && type != WIFI_PKT_DATA) return;

    auto* pkt = static_cast<wifi_promiscuous_pkt_t*>(buf);
    // 802.11 header: addr2 (transmitter) starts at offset 10.
    const uint8_t* addr2 = pkt->payload + 10;
    if (!macEqual(addr2, g_radio->_huntMac)) return;

    g_radio->pushSample(pkt->rx_ctrl.rssi, millis());
}

void RadioService::pushSample(int rssi, uint32_t atMs) {
    // Our own index needs no ordering. Load the consumer's tail with acquire,
    // so its read of a slot completes before this overwrites it.
    const uint32_t head = _head.load(std::memory_order_relaxed);
    const uint32_t next = (head + 1) % kQueue;
    if (next == _tail.load(std::memory_order_acquire)) return;  // full: drop the newest
    _queue[head] = Sample{static_cast<int16_t>(rssi), atMs};
    // Store the index last, with release, so the sample is in the slot first.
    _head.store(next, std::memory_order_release);
}

bool RadioService::popSample(int& rssiDbm, uint32_t& atMs) {
    const uint32_t tail = _tail.load(std::memory_order_relaxed);
    // Acquire, so the slot holds the sample written before this index.
    if (tail == _head.load(std::memory_order_acquire)) return false;
    rssiDbm = _queue[tail].rssi;
    atMs    = _queue[tail].atMs;
    // Store the tail last, with release, so the slot is free only after the read.
    _tail.store((tail + 1) % kQueue, std::memory_order_release);
    return true;
}

// -----------------------------------------------------------------------------
class RadioBleCallbacks : public BLEAdvertisedDeviceCallbacks {
public:
    void onResult(BLEAdvertisedDevice dev) override {
        if (!g_radio) return;

        // Copy the address bytes. getAddress() returns a temporary, and a
        // getNative() pointer into it dangles after the full expression.
        BLEAddress addr = dev.getAddress();  // getNative() is not const
        uint8_t          mac[6];
        std::memcpy(mac, addr.getNative(), sizeof(mac));

        if (g_radio->_hunting.load(std::memory_order_acquire) &&
            macEqual(mac, g_radio->_huntMac)) {
            g_radio->pushSample(dev.getRSSI(), millis());
        }
        if (!g_radio->_scanning.load(std::memory_order_acquire)) return;

        g_radio->censusAdd(mac, addr.getType(), dev);

        const int idx = g_radio->findOrAdd(mac);
        if (idx < 0) return;
        RadioTarget& t = g_radio->_targets[idx];
        t.rssi  = static_cast<int8_t>(dev.getRSSI());
        t.isBle = true;
        if (t.name[0] == '\0') {
            if (dev.haveName() && dev.getName().length() > 0) {
                std::strncpy(t.name, dev.getName().c_str(), sizeof(t.name) - 1);
            } else {
                std::snprintf(t.name, sizeof(t.name), "%02X:%02X:%02X:%02X:%02X:%02X",
                              mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
            }
        }
    }
};

namespace {
RadioBleCallbacks g_bleCb;
BLEScan*          g_scan = nullptr;
}  // namespace

// -----------------------------------------------------------------------------
bool RadioService::beginWifi() {
    if (_wifi) return true;
    // Quiesce without powering down; see quiesce(). A start that overlaps a
    // stop leaves the interface unstarted.
    quiesce();
    if (_ap) {
        WiFi.softAPdisconnect(false);
        _apIp[0] = '\0';
        _ap      = false;
    }
    g_radio = this;

    // esp_wifi_set_mode stores the mode in NVS, so a full NVS partition makes
    // it fail. Check it here, because every later call fails with a misleading
    // error.
    if (!WiFi.mode(WIFI_STA)) {
        SD_LOGW("radio", "wifi mode refused - nvs full?");
        g_radio = nullptr;
        return false;
    }
    // This firmware never calls WiFi.begin(), so the station never associates.
    // Scanning and sniffing need the radio up without a link, because an
    // association ties the radio to an AP's traffic schedule.
    //
    // Leave out WiFi.disconnect() too. On a station that never started it
    // clears nothing, and with `eraseap` set it logs this error every time:
    //
    //     if (!started()) { log_e("STA not started! You must call begin first."); }
    delay(50);

    _wifi = true;
    SD_LOGI("radio", "wifi up");
    return true;
}

bool RadioService::beginAp(const char* ssid, const char* pass, uint8_t channel) {
    if (_ap) return true;
    // Quiesce without powering down; see quiesce(). If the app declared
    // Cap::WiFi, beginWifi() has already run and the radio is in STA mode.
    quiesce();
    _wifi   = false;   // AP mode replaces STA without a power-down
    g_radio = this;

    // WPA2 needs eight characters, and softAP() silently opens the network
    // with fewer. Decide here so the log can report it.
    const bool secured = pass && std::strlen(pass) >= 8;

    if (!WiFi.mode(WIFI_AP)) {
        SD_LOGW("radio", "ap mode refused - nvs full?");
        g_radio = nullptr;
        return false;
    }
    // This network has no uplink. It lets a phone reach the page this device
    // serves.
    const bool ok = WiFi.softAP(ssid, secured ? pass : nullptr, channel,
                                /*ssid_hidden*/ 0, /*max_connection*/ 4);
    if (!ok) {
        SD_LOGW("radio", "softAP refused");
        WiFi.mode(WIFI_OFF);
        g_radio = nullptr;
        return false;
    }

    const IPAddress ip = WiFi.softAPIP();
    std::snprintf(_apIp, sizeof(_apIp), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);

    _ap = true;
    SD_LOGI("radio", "ap up: %s ch%u %s at %s", ssid, (unsigned)channel,
            secured ? "wpa2" : "OPEN", _apIp);
    return true;
}

int RadioService::apClients() const {
    return _ap ? WiFi.softAPgetStationNum() : 0;
}

bool RadioService::beginBle() {
    if (_ble) return true;
    // Power the radio down fully here. BLE and WiFi share the front end, and
    // no WiFi start follows, so the stop cannot race a start.
    end();
    g_radio = this;

    BLEDevice::init("");
    g_scan = BLEDevice::getScan();
    g_scan->setAdvertisedDeviceCallbacks(&g_bleCb, /*wantDuplicates*/ true);
    // Scan passively. Active scanning transmits scan requests, which costs
    // power and reveals the device to everything nearby.
    g_scan->setActiveScan(false);
    g_scan->setInterval(80);
    g_scan->setWindow(70);

    _ble = true;
    SD_LOGI("radio", "ble up");
    return true;
}

void RadioService::quiesce() {
    // End CSI before huntStop() drops promiscuous mode, so the driver stops
    // producing CSI and keeps no callback into a stopped consumer.
    endCsi();
    huntStop();
    if (_ble) {
        scanBleStop();
        // Pass false, or BLE cannot start again. deinit(true) calls
        // btMemRelease(), which gives the controller's memory to the heap for
        // good ("this prevents reinitialization", says the framework). The next
        // BLEDevice::init() then fails inside esp_bt_controller_init, and its
        // failure path frees a semaphore in reused heap:
        //
        //     CORRUPT HEAP: Bad head at ... multi_heap_free
        //     btdm_controller_deinit_internal <- btdm_controller_init
        //
        // The controller's memory is static BSS, so keeping it costs no heap.
        BLEDevice::deinit(false);
        g_scan = nullptr;
        _ble   = false;
        SD_LOGI("radio", "ble down");
    }
    if (_wifi) {
        // Delete a scan still in flight. scanWifiStart() refuses while
        // _asyncScan is set, so it never reaches the scanDelete() that clears
        // the driver's scanning bit. The arduino-esp32 layer then reports
        // WIFI_SCAN_RUNNING until its 60-second timeout. Apps such as MOTION
        // often close mid-scan.
        if (_asyncScan || _scanning) WiFi.scanDelete();
        _asyncScan = false;
        _scanning.store(false, std::memory_order_release);

        esp_wifi_set_promiscuous(false);
    }
}

void RadioService::end() {
    quiesce();
    if (_ap) {
        // Disconnect the stations first. Going straight to WIFI_OFF leaves a
        // phone associated to a dead network, and it does not fall back to a
        // working one.
        //
        // Pass false, because mode() below powers down. Passing true runs
        // AP.end() -> enableAP(false) -> mode(WIFI_OFF), so the power-down
        // would happen twice.
        WiFi.softAPdisconnect(false);
        _apIp[0] = '\0';
    }
    // This is the only power-down, for whichever mode was up. Every other path
    // switches mode; see quiesce().
    if (_ap || _wifi) {
        SD_LOGI("radio", _ap ? "ap down" : "wifi down");
        WiFi.mode(WIFI_OFF);
    }
    _ap     = false;
    _wifi   = false;
    g_radio = nullptr;
}

void RadioService::clearTargets() {
    _count = 0;
    std::memset(_targets, 0, sizeof(_targets));
}

int RadioService::findOrAdd(const uint8_t* mac) {
    for (int i = 0; i < _count; ++i) {
        if (macEqual(_targets[i].mac, mac)) return i;
    }
    if (_count >= kMaxTargets) return -1;
    const int i = _count++;
    std::memcpy(_targets[i].mac, mac, 6);
    _targets[i].name[0] = '\0';
    return i;
}

/// Copies a finished WiFi scan into the target list. scanWifi() and
/// scanWifiPoll() both use it, so fill any new RadioTarget field here.
void RadioService::takeScanResults(int found) {
    for (int i = 0; i < found && _count < kMaxTargets; ++i) {
        const uint8_t* bssid = WiFi.BSSID(i);
        if (!bssid) continue;
        const int idx = findOrAdd(bssid);
        if (idx < 0) break;
        RadioTarget& t = _targets[idx];
        t.rssi       = static_cast<int8_t>(WiFi.RSSI(i));
        t.channel    = static_cast<uint8_t>(WiFi.channel(i));
        t.isBle      = false;
        t.open       = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
        t.virtualBss = wifiAddressIsVirtual(bssid[0]);
        const String ssid = WiFi.SSID(i);
        if (ssid.length() > 0) {
            std::strncpy(t.name, ssid.c_str(), sizeof(t.name) - 1);
        } else {
            std::snprintf(t.name, sizeof(t.name), "<hidden %02X%02X>", bssid[4], bssid[5]);
        }
    }
}

int RadioService::scanWifi(uint32_t msPerChannel) {
    if (!_wifi) return 0;
    esp_wifi_set_promiscuous(false);
    clearTargets();

    const int found = WiFi.scanNetworks(false, /*show_hidden*/ true, /*passive*/ false,
                                        msPerChannel);
    takeScanResults(found);
    WiFi.scanDelete();
    SD_LOGI("radio", "wifi scan: %d", _count);
    return _count;
}

bool RadioService::scanWifiStart(uint32_t msPerChannel) {
    if (!_wifi || _asyncScan) return false;
    esp_wifi_set_promiscuous(false);
    WiFi.scanDelete();
    const int r = WiFi.scanNetworks(/*async*/ true, /*hidden*/ true,
                                    /*passive*/ false, msPerChannel);
    _asyncScan = (r == WIFI_SCAN_RUNNING);
    return _asyncScan;
}

bool RadioService::scanWifiPoll() {
    if (!_asyncScan) return false;
    const int found = WiFi.scanComplete();
    if (found == WIFI_SCAN_RUNNING) return false;

    _asyncScan = false;
    if (found < 0) {
        SD_LOGW("radio", "scan refused (%d)", found);
        clearTargets();
        return true;
    }
    clearTargets();
    takeScanResults(found);
    WiFi.scanDelete();
    SD_LOGI("radio", "scan: %d seen, %d kept", found, _count);
    return true;
}

void RadioService::scanBleStart() {
    if (!_ble || !g_scan) return;
    clearTargets();
    _scanning.store(true, std::memory_order_release);
    g_scan->start(0, nullptr, false);  // 0 = run until stopped
}

void RadioService::resetBleCensus() { _census = BleCensus{}; }

/// Adds one advertisement to the population count.
///
/// It runs on the Bluetooth host task. Keep it to an open-addressed probe and
/// a few counters with no allocation, because slower work stalls the stack.
void RadioService::censusAdd(const uint8_t* mac, uint8_t addrType,
                             BLEAdvertisedDevice& dev) {
    ++_census.adverts;

    const uint16_t f = addrFingerprint(mac);
    const int      rssi = dev.getRSSI();

    int slot = static_cast<int>(f) % BleCensus::kSlots;
    for (int probe = 0; probe < BleCensus::kSlots; ++probe) {
        uint16_t& cell = _census.fp[slot];

        if (cell == f) {  // heard before; keep only the strongest level
            if (rssi > _census.best[slot]) {
                _census.best[slot] = static_cast<int8_t>(rssi);
            }
            return;
        }

        if (cell == 0) {  // new device
            // Store the level before claiming the slot. The main loop reads
            // this table during the scan and treats a non-zero `fp` as
            // occupied. Claiming the slot first could show a device at 0 dBm.
            _census.best[slot] = static_cast<int8_t>(rssi);
            cell = f;
            ++_census.devices;

            // mac[5] is the address MSB, because this build's Bluetooth host
            // stores the bytes in reverse order (see BLEAddress). Check the
            // address type too. The byte alone would classify a public address
            // starting 0x4C (Apple) as rotating.
            if (bleAddressIsPrivate(addrTypeIsRandom(addrType), mac[5])) {
                ++_census.rpa;
            }
            if (dev.haveName() && dev.getName().length() > 0) ++_census.named;

            if (dev.haveManufacturerData()) {
                const String md = dev.getManufacturerData();
                // Use .length() for this binary payload. strlen stops at the
                // first zero byte.
                if (md.length() >= 2) {
                    const uint16_t company =
                        static_cast<uint16_t>(static_cast<uint8_t>(md[0])) |
                        static_cast<uint16_t>(static_cast<uint8_t>(md[1])) << 8;
                    countVendor(company);
                }
            }
            return;
        }

        slot = (slot + 1) % BleCensus::kSlots;
    }

    // Every slot is taken, so `devices` is now a lower bound. Flag it.
    _census.full = true;
}

void RadioService::countVendor(uint16_t company) {
    for (int i = 0; i < _census.vendorCount; ++i) {
        if (_census.vendorId[i] == company) {
            ++_census.vendorHits[i];
            return;
        }
    }
    if (_census.vendorCount >= BleCensus::kVendors) return;
    _census.vendorId[_census.vendorCount]   = company;
    _census.vendorHits[_census.vendorCount] = 1;
    ++_census.vendorCount;
}

void RadioService::scanBleStop() {
    _scanning.store(false, std::memory_order_release);
    if (g_scan) g_scan->stop();
}

// -----------------------------------------------------------------------------
bool RadioService::huntWifi(const uint8_t* bssid, uint8_t channel) {
    if (!_wifi || !bssid) return false;
    // Close the gate before resetting the ring. A running hunt's producer
    // would otherwise write through the indices during the reset.
    _hunting.store(false, std::memory_order_release);
    std::memcpy(_huntMac, bssid, 6);
    _head.store(0, std::memory_order_relaxed);
    _tail.store(0, std::memory_order_relaxed);

    esp_wifi_set_promiscuous(false);
    wifi_promiscuous_filter_t filter{};
    filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA;
    esp_wifi_set_promiscuous_filter(&filter);
    esp_wifi_set_promiscuous_rx_cb(&radioPromiscuousCb);
    if (esp_wifi_set_promiscuous(true) != ESP_OK) {
        SD_LOGW("radio", "promiscuous mode refused");
        return false;
    }
    // Parking on the target's channel turns a 0.3 Hz scan into a 10 Hz
    // stream, because every beacon becomes a reading.
    //
    // The driver refuses a channel the country setting forbids and stays on
    // the old one. The hunt would then report a silent target, so log the
    // error, turn the sniffer off and return false.
    const esp_err_t ch = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    if (ch != ESP_OK) {
        SD_LOGW("radio", "channel %u refused (0x%x)",
                static_cast<unsigned>(channel), static_cast<unsigned>(ch));
        esp_wifi_set_promiscuous(false);
        return false;
    }

    _hunting.store(true, std::memory_order_release);
    return true;
}

void RadioService::huntBle(const uint8_t* mac) {
    if (!_ble || !mac) return;
    _hunting.store(false, std::memory_order_release);
    std::memcpy(_huntMac, mac, 6);
    _head.store(0, std::memory_order_relaxed);
    _tail.store(0, std::memory_order_relaxed);
    _scanning.store(false, std::memory_order_release);
    _hunting.store(true, std::memory_order_release);
    if (g_scan) g_scan->start(0, nullptr, false);
}

// -----------------------------------------------------------------------------
//  Channel state information
// -----------------------------------------------------------------------------
void radioCsiCb(void* ctx, wifi_csi_info_t* info) {
    (void)ctx;
    // Load the gate with acquire. beginCsi() emptied the ring before setting
    // it, and the acquire makes that reset visible on this core.
    if (!g_radio || !g_radio->_csi.load(std::memory_order_acquire) || !info ||
        !info->buf || info->len == 0)
        return;

    // Accept one transmitter only. A metric that mixed several access points
    // would report a change whenever a different one was heard.
    if (!macEqual(info->mac, g_radio->_huntMac)) return;

    const uint32_t head = g_radio->_csiHead.load(std::memory_order_relaxed);
    const uint32_t next = (head + 1) % RadioService::kCsiQueue;
    if (next == g_radio->_csiTail.load(std::memory_order_acquire)) {
        // The ring is full. Drop the newest frame and count it, so the WiFi
        // task never blocks.
        //
        // Increment with a load and a store instead of fetch_add. This build
        // passes -mdisable-hardware-atomics, so a read-modify-write calls
        // libatomic, which disables interrupts. Only this task writes the
        // counter, so a load and a store are enough.
        g_radio->_csiDropped.store(
            g_radio->_csiDropped.load(std::memory_order_relaxed) + 1,
            std::memory_order_relaxed);
        return;
    }

    CsiFrame& f = g_radio->_csiQueue[head];
    uint16_t  n = info->len;
    if (n > CsiFrame::kMaxBytes) n = CsiFrame::kMaxBytes;
    std::memcpy(f.data, info->buf, n);
    f.len              = n;
    f.firstWordInvalid = info->first_word_invalid;
    f.rssi             = static_cast<int8_t>(info->rx_ctrl.rssi);
    f.atMs             = millis();

    // Store the index last, with release, so the 384-byte copy lands before
    // the index hands it over.
    g_radio->_csiHead.store(next, std::memory_order_release);
}

/// Turns CSI and the sniffer off. beginCsi()'s failure exit and endCsi() both
/// use it, so a failed start is undone the same way as a normal stop.
static void csiTeardown() {
    esp_wifi_set_csi(false);
    esp_wifi_set_csi_rx_cb(nullptr, nullptr);
    esp_wifi_set_promiscuous(false);
}

bool RadioService::beginCsi(const uint8_t* bssid, uint8_t channel) {
    if (!_wifi || !bssid) return false;
    std::memcpy(_huntMac, bssid, 6);
    _csiHead.store(0, std::memory_order_relaxed);
    _csiTail.store(0, std::memory_order_relaxed);
    _csiDropped.store(0, std::memory_order_relaxed);

    // Each failure below leaves the sniffer running with `_csi` still false,
    // and endCsi() then does nothing. Route every failure through giveUp() so
    // the radio leaves promiscuous mode.
    const auto giveUp = [] { csiTeardown(); return false; };

    // Start the sniffer first. CSI comes only from received packets, and a
    // disconnected station receives none.
    esp_wifi_set_promiscuous(false);
    wifi_promiscuous_filter_t filter{};
    filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA;
    esp_wifi_set_promiscuous_filter(&filter);
    esp_wifi_set_promiscuous_rx_cb(&radioPromiscuousCb);
    if (esp_wifi_set_promiscuous(true) != ESP_OK) {
        SD_LOGW("radio", "promiscuous mode refused");
        return giveUp();
    }
    // The driver refuses a channel the country setting forbids and stays on
    // the old one. CSI would then run on the wrong channel and get no frames.
    const esp_err_t ch = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    if (ch != ESP_OK) {
        SD_LOGW("radio", "channel %u refused (0x%x)",
                static_cast<unsigned>(channel), static_cast<unsigned>(ch));
        return giveUp();
    }

    wifi_csi_config_t cfg{};
    cfg.lltf_en           = true;
    cfg.htltf_en          = true;
    cfg.stbc_htltf2_en    = true;
    cfg.ltf_merge_en      = true;
    // This is the only change from the defaults. Channel filtering smooths
    // each sub-carrier against its neighbours. That removes the fine structure
    // across frequency that a moving person creates.
    cfg.channel_filter_en = false;
    cfg.manu_scale        = false;  // the hardware picks the scale; the metric
    cfg.shift             = 0;      // is normalised, so the choice has no effect

    if (esp_wifi_set_csi_config(&cfg) != ESP_OK) {
        SD_LOGW("radio", "csi config rejected");
        return giveUp();
    }
    if (esp_wifi_set_csi_rx_cb(&radioCsiCb, nullptr) != ESP_OK) {
        SD_LOGW("radio", "csi callback refused");
        return giveUp();
    }
    if (esp_wifi_set_csi(true) != ESP_OK) {
        SD_LOGW("radio", "csi not supported by this build");
        return giveUp();
    }

    _csi.store(true, std::memory_order_release);
    SD_LOGI("radio", "csi up on ch%u, bssid %02X:%02X:%02X:%02X:%02X:%02X",
            static_cast<unsigned>(channel), bssid[0], bssid[1], bssid[2],
            bssid[3], bssid[4], bssid[5]);
    return true;
}

void RadioService::endCsi() {
    if (!_csi.load(std::memory_order_relaxed)) return;
    _csi.store(false, std::memory_order_release);
    csiTeardown();
}

bool RadioService::popCsi(CsiFrame& out) {
    const uint32_t tail = _csiTail.load(std::memory_order_relaxed);
    if (tail == _csiHead.load(std::memory_order_acquire)) return false;
    out = _csiQueue[tail];
    // Store the tail with release after the copy, or the producer could refill
    // the slot during the read.
    _csiTail.store((tail + 1) % kCsiQueue, std::memory_order_release);
    return true;
}

void RadioService::huntStop() {
    _hunting.store(false, std::memory_order_release);
    if (_wifi) esp_wifi_set_promiscuous(false);
}

}  // namespace sd
