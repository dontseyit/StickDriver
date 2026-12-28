#include "sensors/Sensor.h"

#include "services/PortService.h"

namespace sd::sensors {

SensorRegistry& SensorRegistry::instance() {
    static SensorRegistry reg;  // built on first use, before any registrar
    return reg;
}

bool SensorRegistry::add(const SensorInfo& info, SensorFactory factory) {
    // A null factory is valid. It registers a part this firmware can name but
    // not read.
    if (_count >= kMaxSensors) return false;
    _entries[_count++] = SensorEntry{&info, factory};
    return true;
}

const SensorEntry* SensorRegistry::identify(PortService& port,
                                            uint8_t      addr) const {
    // Two passes: entries with an identity register first, then entries that
    // claim the address alone. A part that proves itself therefore always wins.
    //
    // 0x57 needs this. A MAX30102 and M5Stack's ultrasonic unit share it, and
    // only the MAX30102 has a part-ID register. Static initialisers in
    // different translation units run in no defined order, so a single pass
    // would let the link order pick between the two.
    for (int pass = 0; pass < 2; ++pass) {
        const bool wantId = (pass == 0);
        for (int i = 0; i < _count; ++i) {
            const SensorInfo& info = *_entries[i].info;
            if (info.hasId != wantId) continue;

            bool claims = false;
            for (int a = 0; a < kMaxAddrs && info.addr[a]; ++a) {
                if (info.addr[a] == addr) { claims = true; break; }
            }
            if (!claims) continue;

            if (info.hasId) {
                uint8_t id = 0;
                if (!port.readReg(addr, info.idReg, id) || id != info.idVal)
                    continue;
            }
            return &_entries[i];
        }
    }
    return nullptr;
}

SensorDriver* SensorRegistry::create(const SensorEntry& entry,
                                     uint8_t            addr) const {
    if (!entry.factory) return nullptr;
    SensorDriver* d = entry.factory();
    if (!d) return nullptr;
    d->_info = entry.info;
    d->_addr = addr;
    return d;
}

SensorRegistrar::SensorRegistrar(const SensorInfo& info, SensorFactory factory) {
    SensorRegistry::instance().add(info, factory);
}

}  // namespace sd::sensors
