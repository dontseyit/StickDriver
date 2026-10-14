#include "services/Settings.h"

#include "core/Log.h"

#include <nvs.h>

#include <cstring>

namespace sd {

namespace {
/// True when the namespace exists. Logs nothing when it does not.
///
/// A read-only open of a namespace that holds nothing yet fails, and
/// Preferences::begin() then logs `nvs_open failed: NOT_FOUND` at ERROR level.
/// nvs_open itself logs nothing, so this calls it directly.
bool namespaceExists(const char* ns) {
    nvs_handle_t    h   = 0;
    const esp_err_t err = nvs_open(ns, NVS_READONLY, &h);
    if (err != ESP_OK) return false;
    nvs_close(h);
    return true;
}
}  // namespace

Settings::Settings(const char* ns, bool readOnly) {
    char safe[16];
    std::strncpy(safe, ns ? ns : "default", sizeof(safe) - 1);
    safe[sizeof(safe) - 1] = '\0';

    // A read-only open of a missing namespace leaves _ok false without a log.
    // A read-write open creates the namespace, so its failure is a real error
    // and gets logged.
    if (readOnly && !namespaceExists(safe)) return;

    _ok = _prefs.begin(safe, readOnly);
    if (!_ok) SD_LOGW("settings", "could not open namespace '%s'", safe);
}

Settings::~Settings() {
    if (_ok) _prefs.end();
}

bool Settings::has(const char* key) const { return _ok && _prefs.isKey(key); }

// Check has() first. Each Preferences getter logs an error for a key that was
// never written, and every setting starts unwritten.
float   Settings::getFloat(const char* k, float def) const   { return has(k) ? _prefs.getFloat(k, def) : def; }
int32_t Settings::getInt(const char* k, int32_t def) const   { return has(k) ? _prefs.getInt(k, def) : def; }
bool    Settings::getBool(const char* k, bool def) const     { return has(k) ? _prefs.getBool(k, def) : def; }

namespace {
/// Preferences setters return the bytes written, or zero on any refusal,
/// including a full partition. This logs the same message for every refusal.
bool stored(const char* key, size_t wrote, size_t want) {
    if (wrote == want) return true;
    SD_LOGW("settings", "'%s' (%u bytes) not stored - nvs full?", key,
            static_cast<unsigned>(want));
    return false;
}
}  // namespace

// Preferences stores a bool through putUChar, so it writes one byte.
bool Settings::putFloat(const char* k, float v) { return _ok && stored(k, _prefs.putFloat(k, v), sizeof(float)); }
bool Settings::putInt(const char* k, int32_t v) { return _ok && stored(k, _prefs.putInt(k, v), sizeof(int32_t)); }
bool Settings::putBool(const char* k, bool v)   { return _ok && stored(k, _prefs.putBool(k, v), 1); }

bool Settings::getBlob(const char* key, void* out, size_t len) const {
    if (!has(key)) return false;
    if (_prefs.getBytesLength(key) != len) return false;
    return _prefs.getBytes(key, out, len) == len;
}

bool Settings::putBlob(const char* key, const void* in, size_t len) {
    return _ok && stored(key, _prefs.putBytes(key, in, len), len);
}

void Settings::remove(const char* key) { if (_ok) _prefs.remove(key); }
void Settings::clearAll()              { if (_ok) _prefs.clear(); }

}  // namespace sd
