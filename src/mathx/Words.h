#pragma once
// -----------------------------------------------------------------------------
//  Words: short text for time spans and record labels on a small screen.
//
//  Durations come in two widths. A log column has three characters, and a
//  stats row has more. The unit thresholds for sayDuration() and
//  sayDurationLong() are defined once here and tested.
//
//  The code makes no hardware calls and is unit-tested on the host.
// -----------------------------------------------------------------------------
#include <cstddef>
#include <cstdint>

namespace sd {

/// Each unit gives way to the next at these thresholds. Seconds run to 90 s,
/// minutes to an hour and a half, and hours to two days. Seconds run past 60 so
/// "80s" can show, because people most often want the second minute exactly.
constexpr uint32_t kSecondsUntil = 90u;
constexpr uint32_t kMinutesUntil = 5400u;
constexpr uint32_t kHoursUntil   = 172800u;

/// Writes the shortest form: "45s", "12 min", "3 h", "2 days".
void sayDuration(uint32_t sec, char* out, size_t n);

/// Writes the same spans with the next finer unit: "45 s", "12 min",
/// "3 h 12 m", "2 d 4 h".
void sayDurationLong(uint32_t sec, char* out, size_t n);

/// Writes an age in milliseconds at log-column width: "45s", "12m", "3h", "2d".
void sayAge(uint32_t ms, char* out, size_t n);

/// The number of codes sayCode() can spell. The four letters alternate
/// consonant and vowel, so the count is 18 * 5 * 18 * 5.
constexpr uint32_t kCodeSpace = 8100u;

/// Writes four pronounceable letters for `seed` to `out[0..3]`, with no
/// terminator.
///
/// The device has no clock, so records cannot be named by time. A code such as
/// "BOKA" is a label the user can say out loud. Consonants and vowels alternate
/// so every code can be pronounced.
///
/// The result depends only on the seed. The caller chooses the seed and
/// handles collisions, because only the caller knows what else is already
/// named. kCodeSpace is the number of distinct codes.
void sayCode(uint32_t seed, char* out);

}  // namespace sd
