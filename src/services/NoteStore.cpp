#include "services/NoteStore.h"

#include "core/Log.h"

#include <LittleFS.h>

#include <cstdio>
#include <cstring>

namespace sd {
namespace {

constexpr const char* kDir = "/notes";

/// The bytes read from each note to build its title. The list reads no more
/// of each file.
constexpr size_t kHeadBytes = 160;

}  // namespace

// -----------------------------------------------------------------------------
NoteStore& NoteStore::instance() {
    static NoteStore store;  // constructed on first use
    return store;
}

void NoteStore::pathFor(uint32_t id, char* out, size_t cap) {
    // NoteText both formats and parses the name, so the two always agree.
    char name[16];
    noteNameFor(id, name, sizeof(name));
    std::snprintf(out, cap, "%s/%s", kDir, name);
}

bool NoteStore::begin() {
    if (_ready) return true;
    _fault[0] = '\0';

    // Format on failure. A blank partition fails to mount on the first run.
    if (!LittleFS.begin(/*formatOnFail*/ true)) {
        std::snprintf(_fault, sizeof(_fault), "flash would not mount");
        SD_LOGW("notes", "LittleFS mount failed");
        return false;
    }
    if (!LittleFS.exists(kDir)) LittleFS.mkdir(kDir);

    _ready = true;
    reindex();
    SD_LOGI("notes", "%d notes, %lu bytes used", _count,
            static_cast<unsigned long>(_used));
    return true;
}

const NoteStore::Entry& NoteStore::at(int i) const {
    static const Entry kNone{};
    if (i < 0 || i >= _count) return kNone;
    return _index[i];
}

uint32_t NoteStore::freeBytes() const {
    if (!_ready) return 0;
    const size_t total = LittleFS.totalBytes();
    const size_t used  = LittleFS.usedBytes();
    return (total > used) ? static_cast<uint32_t>(total - used) : 0u;
}

// -----------------------------------------------------------------------------
bool NoteStore::describe(uint32_t id, Entry& out) const {
    char path[40];
    pathFor(id, path, sizeof(path));

    File f = LittleFS.open(path, "r");
    if (!f) return false;

    out.id    = id;
    out.bytes = static_cast<uint32_t>(f.size());

    char   head[kHeadBytes + 1];
    size_t n = f.readBytes(head, kHeadBytes);
    head[n]  = '\0';
    f.close();

    noteTitle(head, out.title, sizeof(out.title));
    std::snprintf(out.meta, sizeof(out.meta), "%lu bytes",
                  static_cast<unsigned long>(out.bytes));
    return true;
}

void NoteStore::reindex() {
    _count = 0;
    _next  = 1;
    _used  = 0;
    if (!_ready) return;

    File dir = LittleFS.open(kDir);
    if (!dir || !dir.isDirectory()) return;

    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        if (f.isDirectory()) continue;

        // The name is the id. Skip a file whose name does not parse. This
        // store did not write it, so its bytes and number stay out of the
        // totals.
        uint32_t id = 0;
        if (!noteIdFromName(f.name(), id)) continue;

        const uint32_t bytes = static_cast<uint32_t>(f.size());
        f.close();

        if (id >= _next) _next = id + 1;
        _used += bytes;

        if (_count >= kNoteMaxCount) continue;
        if (describe(id, _index[_count])) ++_count;
    }
    dir.close();

    // Sort newest first. The directory lists at most 64 entries, nearly in
    // order already, and insertion sort handles that case fastest.
    for (int i = 1; i < _count; ++i) {
        const Entry key = _index[i];
        int         j   = i - 1;
        while (j >= 0 && _index[j].id < key.id) {
            _index[j + 1] = _index[j];
            --j;
        }
        _index[j + 1] = key;
    }
}

// -----------------------------------------------------------------------------
bool NoteStore::add(const char* body, size_t len) {
    if (!_ready) return false;
    if (!body) return false;
    if (_count >= kNoteMaxCount) {
        std::snprintf(_fault, sizeof(_fault), "full - %d notes", kNoteMaxCount);
        return false;
    }
    if (len > kNoteMaxBytes) len = kNoteMaxBytes;

    // Normalise the text before storing it, so the phone and the panel show
    // the same characters. See mathx/NoteText.h.
    char text[kNoteMaxBytes + 1];
    std::memcpy(text, body, len);
    text[len] = '\0';
    const size_t n = noteSanitise(text, len);

    if (!noteHasContent(text)) {
        std::snprintf(_fault, sizeof(_fault), "nothing in it");
        return false;
    }
    if (freeBytes() < n + 4096) {
        // Keep 4 KB free for LittleFS's own blocks. A full filesystem also
        // refuses deletes.
        std::snprintf(_fault, sizeof(_fault), "no room on flash");
        return false;
    }

    char path[40];
    pathFor(_next, path, sizeof(path));
    File f = LittleFS.open(path, "w");
    if (!f) {
        std::snprintf(_fault, sizeof(_fault), "flash refused the write");
        return false;
    }
    const size_t wrote = f.write(reinterpret_cast<const uint8_t*>(text), n);
    f.close();

    if (wrote != n) {
        // Delete a short write. Half a note looks like a complete one.
        LittleFS.remove(path);
        std::snprintf(_fault, sizeof(_fault), "short write - not kept");
        return false;
    }

    _fault[0] = '\0';
    reindex();
    return true;
}

bool NoteStore::read(uint32_t id, char* out, size_t cap) const {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    if (!_ready || id == 0) return false;

    char path[40];
    pathFor(id, path, sizeof(path));
    File f = LittleFS.open(path, "r");
    if (!f) return false;

    const size_t n = f.readBytes(out, cap - 1);
    out[n]         = '\0';
    f.close();
    return true;
}

bool NoteStore::remove(uint32_t id) {
    if (!_ready || id == 0) return false;

    char path[40];
    pathFor(id, path, sizeof(path));
    if (!LittleFS.remove(path)) return false;

    reindex();
    return true;
}

}  // namespace sd
