#pragma once
// -----------------------------------------------------------------------------
//  NoteStore keeps notes on flash, one file each.
//
//  Settings keep small values in NVS. Notes go to the 1.5 MB `spiffs`
//  partition, so they leave NVS for the apps. LittleFS mounts that partition
//  by its label with no configuration.
//
//  The directory is the index. Each id is a filename, the newest id is the
//  largest one present, and begin() walks the directory. A separate index file
//  would go stale between writes and hide notes that exist on flash.
// -----------------------------------------------------------------------------
#include "mathx/NoteText.h"

#include <cstdint>

namespace sd {

/// More notes than two buttons can page through. The index takes about five
/// kilobytes of RAM at this size.
constexpr int kNoteMaxCount = 64;


class NoteStore {
public:
    /// The one store. NOTES reads it on the panel, and CONSOLE's notes pages
    /// write it from a phone.
    static NoteStore& instance();

    struct Entry {
        uint32_t id    = 0;
        uint32_t bytes = 0;
        char     title[kNoteTitleLen + 1]{};
        /// The second line of a list row. It holds the note's size, because
        /// that line is 8 px tall and the Turkish font needs 16.
        char     meta[16]{};
    };

    /// Mounts and indexes the store. The first call formats a blank partition
    /// and blocks for a few seconds, so draw a frame before calling it.
    bool begin();
    bool ready() const { return _ready; }
    /// The last failure, in words for the screen. Empty when nothing failed.
    const char* fault() const { return _fault; }

    int          count() const { return _count; }
    /// Returns note `i`, newest first, so the note just written is at the top.
    const Entry& at(int i) const;

    /// Sanitises `body` and writes it. False when it is blank, when the store
    /// is full, or when flash refused; `fault()` says which.
    bool add(const char* body, size_t len);

    /// Reads a whole note into `out`, NUL-terminated. False when the id is
    /// unknown or flash refused.
    bool read(uint32_t id, char* out, size_t cap) const;

    bool remove(uint32_t id);

    uint32_t usedBytes() const { return _used; }
    /// Free bytes on the partition. Flash usually fills before kNoteMaxCount.
    uint32_t freeBytes() const;

private:
    void reindex();
    bool describe(uint32_t id, Entry& out) const;
    static void pathFor(uint32_t id, char* out, size_t cap);

    Entry    _index[kNoteMaxCount]{};
    int      _count = 0;
    uint32_t _next  = 1;
    uint32_t _used  = 0;
    bool     _ready = false;
    char     _fault[40]{};
};

/// Returns the store. Every caller reaches it through this function.
inline NoteStore& noteStore() { return NoteStore::instance(); }

}  // namespace sd
