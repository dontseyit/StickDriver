#pragma once
// -----------------------------------------------------------------------------
//  The set of apps built into this firmware. SD_REGISTER_APP fills it during
//  static initialisation. The storage is a function-local static, so it exists
//  before the first registrar runs, in any link order.
// -----------------------------------------------------------------------------
#include "core/App.h"

#include <cstddef>

namespace sd {

class AppRegistry {
public:
    static constexpr size_t kMaxApps = 48;

    static AppRegistry& instance();

    /// Keeps a pointer to `info`, so `info` must outlive the registry.
    bool add(const AppInfo& info, AppFactory factory);
    bool add(AppInfo&&, AppFactory) = delete;  ///< a temporary would dangle

    size_t          count() const { return _count; }
    const AppEntry& at(size_t i) const { return _entries[i]; }
    const AppEntry* find(const char* id) const;

    /// Stable sort by AppInfo::order, then by title, so launcher order does not
    /// depend on link order. Group is not a sort key.
    void sort();

    /// Empties the registry. Tests call it so each one starts from empty.
    void clear() { _count = 0; }

private:
    AppRegistry() = default;

    AppEntry _entries[kMaxApps]{};
    size_t   _count = 0;
};

}  // namespace sd
