// -----------------------------------------------------------------------------
//  NvsInventory: a read-only listing of the settings partition.
//
//  nvs_entry_find/next/info walk every key in the partition and return its
//  namespace, name and type. The page lists every key this way, so services
//  and apps need no hook to appear in it.
//
//  A scalar shows its stored value, so calibration such as the microphone
//  offset and the thermal plateau is readable. A blob shows only its type and
//  size. Decoding one, such as the 776-byte `mood/apps`, would need its struct
//  here; keep record layouts out of the web layer.
//
//  The per-namespace sizes show what fills the partition. A full partition
//  makes every save fail, and WiFi fails to start because its driver cannot
//  store its mode. Only the Arduino core log reports it.
//
//  The page opens NVS read-only. Keep it without edit or delete: a calibration
//  changed from a phone breaks measurements silently, with no record of when.
//
//  The access point key is in this partition. The page skips it by name, so it
//  stays hidden even if blobs start showing values.
// -----------------------------------------------------------------------------
#include "web/Console.h"

#include <nvs.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace sd {
namespace {

/// One key, as the partition describes it.
struct NvsEntry {
    const char* ns    = "";
    const char* key   = "";
    nvs_type_t  type  = NVS_TYPE_ANY;
    /// Bytes on flash for a blob or string; zero for a scalar.
    uint32_t    bytes = 0;
    /// The stored value, formatted by its NVS type with no interpretation.
    const char* value = "";
    /// A possible meaning of the value, such as `95 as float`, or empty.
    ///
    /// The page shows it beside the raw value. Arduino's Preferences stores a
    /// float as an i32 with the same bits and a bool as an i8, so `95.0` and
    /// `1120403456` are the same four bytes. NVS does not record which was
    /// meant.
    const char* reading = "";
};

/// The short name of an NVS type, such as "u32" or "blob".
const char* nvsTypeName(nvs_type_t t);

/// Distinct namespaces into `out`, in the order first found. Returns how many.
int nvsNamespaces(char out[][NVS_NS_NAME_MAX_SIZE], int max);

/// Call `row` once for every key in `ns`, in partition order, and return the
/// count. The access point key is skipped. Nothing is buffered, so a page can
/// stream the rows.
int nvsWalk(const char* ns, void (*row)(const NvsEntry&, void*), void* ctx);

struct NvsTotals {
    uint32_t used  = 0;
    uint32_t freeE = 0;
    uint32_t total = 0;
};
bool nvsTotals(NvsTotals& out);

constexpr const char* kPart = NVS_DEFAULT_PART_NAME;

/// The access point key, hidden by name as well as by the size-only rule for
/// blobs. Keep these equal to kNs and kKeyKey in web/ConsoleApp.cpp.
constexpr const char* kHiddenNs  = "console";
constexpr const char* kHiddenKey = "apkey";

bool hidden(const char* ns, const char* key) {
    return std::strcmp(ns, kHiddenNs) == 0 && std::strcmp(key, kHiddenKey) == 0;
}

/// Whether these four bytes read as a float somebody plausibly stored.
///
/// A small integer read as a float is a denormal (5 becomes 7e-45). The test
/// accepts only finite magnitudes from 1e-6 to 1e9, so small integers fail it.
bool plausibleFloat(int32_t raw, float& out) {
    std::memcpy(&out, &raw, sizeof(out));
    if (!std::isfinite(out)) return false;
    if (out == 0.0f) return false;   // zero reads the same as an integer
    const float m = std::fabs(out);
    return m >= 1e-6f && m <= 1e9f;
}

/// Write the stored value into `out` and a possible meaning into `say`. Either
/// may be empty. Sets `bytes` for a string or a blob.
void readValue(nvs_handle_t h, const nvs_entry_info_t& info, char* out, size_t cap,
               char* say, size_t sayCap, uint32_t& bytes) {
    out[0] = '\0';
    say[0] = '\0';
    bytes  = 0;

    switch (info.type) {
        // Preferences stores a bool as a one-byte integer, so 0 and 1 also get
        // a bool reading.
        case NVS_TYPE_U8:  {
            uint8_t v;
            if (nvs_get_u8(h, info.key, &v) == ESP_OK) {
                std::snprintf(out, cap, "%u", static_cast<unsigned>(v));
                if (v < 2) std::snprintf(say, sayCap, "%s as bool", v ? "true" : "false");
            }
            break;
        }
        case NVS_TYPE_I8:  {
            int8_t v;
            if (nvs_get_i8(h, info.key, &v) == ESP_OK) {
                std::snprintf(out, cap, "%d", static_cast<int>(v));
                if (v == 0 || v == 1) std::snprintf(say, sayCap, "%s as bool", v ? "true" : "false");
            }
            break;
        }
        case NVS_TYPE_U16: { uint16_t v; if (nvs_get_u16(h, info.key, &v) == ESP_OK) std::snprintf(out, cap, "%u", static_cast<unsigned>(v)); break; }
        case NVS_TYPE_I16: { int16_t  v; if (nvs_get_i16(h, info.key, &v) == ESP_OK) std::snprintf(out, cap, "%d", static_cast<int>(v)); break; }
        case NVS_TYPE_U32: { uint32_t v; if (nvs_get_u32(h, info.key, &v) == ESP_OK) std::snprintf(out, cap, "%lu", static_cast<unsigned long>(v)); break; }
        case NVS_TYPE_I32: {
            // Preferences writes a float as an i32 with the same bits, so most
            // of this device's calibration is stored as i32. Show both
            // readings, because NVS does not record which one was meant.
            int32_t v;
            if (nvs_get_i32(h, info.key, &v) == ESP_OK) {
                std::snprintf(out, cap, "%ld", static_cast<long>(v));
                float f;
                if (plausibleFloat(v, f)) {
                    std::snprintf(say, sayCap, "%.4g as float", static_cast<double>(f));
                }
            }
            break;
        }
        case NVS_TYPE_U64: { uint64_t v; if (nvs_get_u64(h, info.key, &v) == ESP_OK) std::snprintf(out, cap, "%llu", static_cast<unsigned long long>(v)); break; }
        case NVS_TYPE_I64: { int64_t  v; if (nvs_get_i64(h, info.key, &v) == ESP_OK) std::snprintf(out, cap, "%lld", static_cast<long long>(v)); break; }

        case NVS_TYPE_STR: {
            // A string that fits the row goes in the raw column unchanged. A
            // longer one shows only its length.
            size_t len = 0;
            if (nvs_get_str(h, info.key, nullptr, &len) != ESP_OK) break;
            bytes = static_cast<uint32_t>(len);
            if (len > 0 && len <= cap) {
                size_t got = cap;
                if (nvs_get_str(h, info.key, out, &got) != ESP_OK) out[0] = '\0';
            } else if (len > cap) {
                std::snprintf(say, sayCap, "%lu characters", static_cast<unsigned long>(len - 1));
            }
            break;
        }
        case NVS_TYPE_BLOB: {
            size_t len = 0;
            if (nvs_get_blob(h, info.key, nullptr, &len) == ESP_OK) {
                bytes = static_cast<uint32_t>(len);
            }
            break;
        }
        default: break;
    }
}

// -----------------------------------------------------------------------------
const char* nvsTypeName(nvs_type_t t) {
    switch (t) {
        case NVS_TYPE_U8:   return "u8";
        case NVS_TYPE_I8:   return "i8";
        case NVS_TYPE_U16:  return "u16";
        case NVS_TYPE_I16:  return "i16";
        case NVS_TYPE_U32:  return "u32";
        case NVS_TYPE_I32:  return "i32";
        case NVS_TYPE_U64:  return "u64";
        case NVS_TYPE_I64:  return "i64";
        case NVS_TYPE_STR:  return "str";
        case NVS_TYPE_BLOB: return "blob";
        default:            return "?";
    }
}

int nvsNamespaces(char out[][NVS_NS_NAME_MAX_SIZE], int max) {
    if (!out || max <= 0) return 0;

    int             n  = 0;
    nvs_iterator_t  it = nullptr;
    esp_err_t       res = nvs_entry_find(kPart, nullptr, NVS_TYPE_ANY, &it);
    while (res == ESP_OK && it) {
        nvs_entry_info_t info{};
        nvs_entry_info(it, &info);

        // NVS returns keys in no namespace order, so collect the names first
        // and walk each namespace separately.
        bool seen = false;
        for (int i = 0; i < n; ++i) {
            if (std::strcmp(out[i], info.namespace_name) == 0) { seen = true; break; }
        }
        if (!seen && n < max) {
            std::strncpy(out[n], info.namespace_name, NVS_NS_NAME_MAX_SIZE - 1);
            out[n][NVS_NS_NAME_MAX_SIZE - 1] = '\0';
            ++n;
        }
        res = nvs_entry_next(&it);
    }
    if (it) nvs_release_iterator(it);
    return n;
}

int nvsWalk(const char* ns, void (*row)(const NvsEntry&, void*), void* ctx) {
    if (!ns || !row) return 0;

    nvs_handle_t h = 0;
    // Open read-only, as everywhere in this file.
    const bool haveHandle = (nvs_open(ns, NVS_READONLY, &h) == ESP_OK);

    int            n   = 0;
    nvs_iterator_t it  = nullptr;
    esp_err_t      res = nvs_entry_find(kPart, ns, NVS_TYPE_ANY, &it);
    while (res == ESP_OK && it) {
        nvs_entry_info_t info{};
        nvs_entry_info(it, &info);

        if (!hidden(info.namespace_name, info.key)) {
            char     value[48] = {};
            char     say[32]   = {};
            uint32_t bytes     = 0;
            if (haveHandle) {
                readValue(h, info, value, sizeof(value), say, sizeof(say), bytes);
            }

            NvsEntry e;
            e.ns      = info.namespace_name;
            e.key     = info.key;
            e.type    = info.type;
            e.bytes   = bytes;
            e.value   = value;
            e.reading = say;
            row(e, ctx);
            ++n;
        }
        res = nvs_entry_next(&it);
    }
    if (it) nvs_release_iterator(it);
    if (haveHandle) nvs_close(h);
    return n;
}

bool nvsTotals(NvsTotals& out) {
    nvs_stats_t st{};
    if (nvs_get_stats(kPart, &st) != ESP_OK) return false;
    out.used  = static_cast<uint32_t>(st.used_entries);
    out.freeE = static_cast<uint32_t>(st.free_entries);
    out.total = static_cast<uint32_t>(st.total_entries);
    return true;
}

// -----------------------------------------------------------------------------
//  The page
// -----------------------------------------------------------------------------
void nvsPage(Page& p) {
    p.open();

    WebOut& out = p.out();
    out.put("<h1>STORED</h1>");

    NvsTotals  t;
    const bool haveTotals = nvsTotals(t);
    if (haveTotals && t.total) {
        out.putf("<p class=sub>%lu of %lu entries used &middot; %lu%% of the "
                 "settings partition</p>",
                 static_cast<unsigned long>(t.used),
                 static_cast<unsigned long>(t.total),
                 static_cast<unsigned long>(t.used * 100u / t.total));
    }

    // List one namespace at a time, because NVS returns keys ungrouped.
    char      names[24][NVS_NS_NAME_MAX_SIZE];
    const int nsCount = nvsNamespaces(names, 24);

    for (int i = 0; i < nsCount && !out.gone(); ++i) {
        // Escape names read from flash too, since another app wrote them.
        // escaped() handles names of any length.
        out.put("<h2>");
        out.escaped(names[i]);
        out.put("</h2><table>");

        // The walker streams one row per callback, so memory use does not
        // grow with the number of keys.
        nvsWalk(names[i], [](const NvsEntry& e, void* ctx) {
            auto* o = static_cast<WebOut*>(ctx);
            o->put("<tr><td class=k>");
            o->escaped(e.key);
            o->putf("</td><td class=t>%s</td><td class=v>",
                    nvsTypeName(e.type));

            if (e.value[0]) {
                o->escaped(e.value);
            } else if (e.bytes) {
                o->putf("%lu B", static_cast<unsigned long>(e.bytes));
            } else {
                o->put("&mdash;");
            }

            // The reading goes under the raw value in a dimmer colour, so the
            // stored value stays clear.
            if (e.reading[0]) {
                o->put("<span class=r>");
                o->escaped(e.reading);
                o->put("</span>");
            }
            o->put("</td></tr>");
        }, &out);

        out.put("</table>");
    }
}

/// Styles the type column between key and value. Rows on other pages have two
/// columns.
const char kNvsCss[] PROGMEM = "td.t{color:#4a525e;width:3.4em}";

/// The page note. It tells the reader that blobs show sizes only and that the
/// access point key is skipped.
const char kNvsNote[] PROGMEM =
    "<p class=foot>Read only. A scalar is self-describing so its value is "
    "shown; a blob is a struct this page has never heard of, so it gets a size "
    "and no more &mdash; decoding it would mean putting every app's record "
    "layout in here. The access point key is skipped.</p>";

constexpr PageInfo kNvsPage{
    .path   = "/nvs",
    .method = Method::Get,
    .title  = "STORED",
    .nav    = "the raw store",
    .note   = kNvsNote,
    .css    = kNvsCss,
    .fn     = nvsPage,
};

SD_REGISTER_PAGE(NvsPage, kNvsPage)

}  // namespace
}  // namespace sd
