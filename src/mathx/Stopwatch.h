#pragma once
// -----------------------------------------------------------------------------
//  Stopwatch: the arithmetic of a clock that runs, pauses and counts down,
//  and the text a clock is printed as.
//
//  Every call takes `nowMs` instead of reading a clock, so a pause, a resume
//  and a spent deadline are checkable on a host. Differences are unsigned, so
//  the 32-bit millisecond counter's wrap costs nothing.
// -----------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace sd {

class Stopwatch {
public:
    /// What a running clock counts from, and what earlier runs banked. One
    /// struct, so a stored record holds it whole.
    struct State {
        uint32_t accMs   = 0;
        uint32_t sinceMs = 0;
        bool     running = false;
    };

    bool running() const { return _s.running; }

    /// Neither running nor holding time: the state a reset leaves.
    bool idle() const { return !_s.running && _s.accMs == 0; }

    void start(uint32_t nowMs) {
        if (_s.running) return;
        _s.sinceMs = nowMs;
        _s.running = true;
    }

    void pause(uint32_t nowMs) {
        if (!_s.running) return;
        _s.accMs += nowMs - _s.sinceMs;
        _s.running = false;
    }

    void reset() { _s = State{}; }

    uint32_t elapsedMs(uint32_t nowMs) const {
        return _s.running ? _s.accMs + (nowMs - _s.sinceMs) : _s.accMs;
    }

    /// What is left of `targetMs`. Zero once spent, never negative.
    uint32_t remainingMs(uint32_t nowMs, uint32_t targetMs) const {
        const uint32_t gone = elapsedMs(nowMs);
        return (gone >= targetMs) ? 0u : targetMs - gone;
    }

    State state() const { return _s; }
    void  restore(const State& s) { _s = s; }

private:
    State _s;
};

/// Whether a record saved in `savedBoot` at `savedAtMs` still describes this
/// boot's clock.
///
/// The boot number catches a reboot that has run past the uptime the record
/// was written at, which the stamp alone misses. The stamp catches a boot
/// number that repeats.
inline bool restorable(uint32_t savedBoot, uint32_t nowBoot, uint32_t savedAtMs,
                       uint32_t nowMs) {
    return savedBoot == nowBoot && savedAtMs <= nowMs;
}

/// The longest countdown is 9:59, which keeps the readout at seven glyphs.
constexpr uint32_t kMaxHours = 9;

/// Hours and minutes as a duration.
constexpr uint32_t hmToMs(uint32_t hours, uint32_t minutes) {
    return (hours * 60u + minutes) * 60u * 1000u;
}

/// Which way writeClock() takes a part-second: a countdown rounds up, a
/// stopwatch rounds down.
enum class Round : uint8_t { Down, Up };

/// `H:MM:SS` from an hour, `M:SS` below one. The first field has no leading
/// zero, which saves a 32 px digit on a 240 px panel.
inline void writeClock(char* out, size_t cap, uint32_t ms, Round r = Round::Down) {
    const uint32_t sec = (r == Round::Up) ? (ms + 999u) / 1000u : ms / 1000u;
    if (sec >= 3600u) {
        std::snprintf(out, cap, "%u:%02u:%02u", static_cast<unsigned>(sec / 3600u),
                      static_cast<unsigned>((sec / 60u) % 60u),
                      static_cast<unsigned>(sec % 60u));
    } else {
        std::snprintf(out, cap, "%u:%02u", static_cast<unsigned>(sec / 60u),
                      static_cast<unsigned>(sec % 60u));
    }
}

/// The part-second as `.CC`, to sit beside a clock rounded down.
inline void writeHundredths(char* out, size_t cap, uint32_t ms) {
    std::snprintf(out, cap, ".%02u", static_cast<unsigned>((ms % 1000u) / 10u));
}

}  // namespace sd
