#pragma once
// -----------------------------------------------------------------------------
//  Psram: allocate and free large scratch buffers.
//
//  Several tools need blocks too large for the stack, such as FFT input and
//  scratch, a waterfall or seconds of PCM. These blocks belong in PSRAM, and
//  each one lives no longer than its app.
//
//  Both paths allocate with heap_caps_malloc, so bigFree() releases either one.
//  Keep the fallback on heap_caps_malloc, because heap_caps_free() on an array
//  from new[] is undefined. bigAlloc() runs no constructors, so use it only for
//  arrays of scalars.
// -----------------------------------------------------------------------------
#include <esp_heap_caps.h>

#include <cstddef>

namespace sd {

/// Allocates `n` elements in PSRAM, or in the default heap if PSRAM is full or
/// absent. Returns null when both fail, so check the result. The memory is
/// uninitialised.
template <typename T>
T* bigAlloc(size_t n) {
    const size_t bytes = sizeof(T) * n;
    void*        p     = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
    if (!p) p = heap_caps_malloc(bytes, MALLOC_CAP_DEFAULT);
    return static_cast<T*>(p);
}

/// Frees a block from bigAlloc(). Null is allowed, as with free().
inline void bigFree(void* p) { heap_caps_free(p); }

}  // namespace sd
