#pragma once
// -----------------------------------------------------------------------------
//  Settings stores values in NVS, one namespace per app.
//
//  Each app's namespace is its AppInfo::id, so key names never collide between
//  apps. Calibrations live here too, and every value survives a battery pull.
// -----------------------------------------------------------------------------
#include <Preferences.h>

#include <cstddef>
#include <cstdint>

namespace sd {

class Settings {
public:
    /// `ns` is truncated to the 15 characters NVS allows.
    Settings(const char* ns, bool readOnly);
    ~Settings();

    bool ok() const { return _ok; }

    /// True when a value is stored under `key`. Logs nothing for a missing key.
    ///
    /// Preferences getters log at ERROR level for a key that was never written,
    /// for example `nvs_get_blob len fail: warmup NOT_FOUND`. isKey() uses the
    /// raw nvs_get_* calls, which log nothing.
    bool has(const char* key) const;

    float   getFloat(const char* key, float def) const;
    int32_t getInt(const char* key, int32_t def) const;
    bool    getBool(const char* key, bool def) const;

    /// Returns false and logs a warning when the write fails.
    ///
    /// A full NVS refuses every write on the device, and the Arduino core only
    /// prints `nvs_set_* fail` to serial. Check the result wherever a lost
    /// write matters.
    bool putFloat(const char* key, float v);
    bool putInt(const char* key, int32_t v);
    bool putBool(const char* key, bool v);

    /// Fixed-size record storage. `getBlob` returns false and leaves `out`
    /// untouched unless a record of exactly `len` bytes is present. A struct
    /// that changes size is therefore ignored.
    bool getBlob(const char* key, void* out, size_t len) const;

    /// Reads a record that starts with `magic` and `version` fields. Returns
    /// false unless the size, the magic and the version all match. A record of
    /// the right size is still copied into `out`, so a caller can log it.
    template <typename T>
    bool getRecord(const char* key, T& out, uint32_t magic, uint16_t version) const {
        return getBlob(key, &out, sizeof(out)) && out.magic == magic &&
               out.version == version;
    }

    /// Returns false and logs a warning when the write fails, like the setters
    /// above.
    bool putBlob(const char* key, const void* in, size_t len);

    void remove(const char* key);
    void clearAll();

private:
    mutable Preferences _prefs;
    bool                _ok = false;
};

}  // namespace sd
