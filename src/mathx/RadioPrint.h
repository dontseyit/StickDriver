#pragma once
// -----------------------------------------------------------------------------
//  RadioPrint: identifies a room by the access points it can see.
//
//  The set of access points a room hears is stable and differs in every
//  building. RadioPrint is the primary room signal, and RoomPrint's sound
//  confirms it. When the two disagree, both results are reported and never
//  averaged.
//
//  The two measures below stay separate. A missing access point and a much
//  weaker one have different causes, and one combined number would give every
//  place a middling match.
//
//    SET     which access points are there at all, weighted by strength. It
//            separates buildings, and places are ranked on it.
//    SIGNAL  how far the levels differ for the ones BOTH captures saw. Two
//            rooms in one house hear the same routers, but the near one reads
//            twenty decibels stronger.
//
//  The overlap is a Ruzicka index. It is the weighted Jaccard of sum-of-minima
//  over sum-of-maxima, with each access point weighted by its own level.
//  Distant routers get little weight, because they appear and disappear
//  regardless of where the device is.
//
//  Both measures use levels relative to each capture's strongest few readings.
//  A body in the way lowers every level together, and absolute levels would
//  read that as a different place. As a result, the radio cannot separate two
//  places with the same PATTERN at different strengths, such as a room and the
//  corridor outside it. The sound usually separates them.
//
//  Only a 32-bit hash of each BSSID is stored.
//
//  The code makes no hardware calls and is unit-tested on the host.
// -----------------------------------------------------------------------------
#include <cstdint>

namespace sd {

/// The number of strongest access points a capture keeps. Twelve is more than
/// the strong access points any room has, and keeps a stored capture under
/// seventy bytes.
constexpr int kRadioMaxAps = 12;

/// The fewest access points a valid capture needs. Fewer cannot identify a
/// place.
constexpr int kRadioMinAps = 3;

/// The fewest access points two captures must share before their level
/// difference counts. With only two, the patterns of any two rooms can match.
constexpr int kRadioMinShared = 3;

/// The number of strongest readings averaged into the reference level.
constexpr int kRadioTopForRef = 3;

/// Returns a stable, one-way 32-bit hash of a BSSID. The value is the same on
/// every machine, whatever its byte order. It is never 0.
uint32_t bssidHash(const uint8_t* mac);

/// Returns true when a Bluetooth address is a rotating one.
///
/// Its caller is the Bluetooth census in services/RadioService.h. Prints hold
/// no Bluetooth addresses.
///
/// `randomType` is true when the advertiser sent a random address instead of a
/// public one. `addrMsb` is the address's most significant byte. NimBLE stores
/// addresses least-significant first, so this is the LAST stored byte.
///
/// Test both arguments. A resolvable private address is a random one whose top
/// two bits are 0b01, and many public addresses start with a byte in that
/// range, such as Apple's 0x4C. Testing the byte alone counts a MacBook as a
/// rotating phone, and a room of permanent hardware reads as passing people.
bool bleAddressIsPrivate(bool randomType, uint8_t addrMsb);

/// Returns true when a WiFi BSSID names a virtual BSS instead of a radio.
///
/// `macMsb` is the FIRST octet of the BSSID, where bit 1 marks a locally
/// administered address. An access point with several SSIDs on one transmitter
/// sets that bit to derive the extra BSSIDs, and those name a network.
///
/// Frames are never sent under a virtual BSSID. The beacons that announce it
/// carry the transmitting radio's address. A filter on received frames by a
/// virtual BSSID (CSI in MOTION, the RSSI hunt in RF FINDER) therefore matches
/// nothing, and both fail silently. MOTION shows a flat reading like a quiet
/// room, and the hunt looks like a device out of range.
bool wifiAddressIsVirtual(uint8_t macMsb);

/// Computes the order MOTION lists access points in. Real radios come first,
/// then virtual ones, each group strongest first. Writes a permutation of
/// 0..n-1 into `order` and returns how many it wrote.
///
/// Virtual-ness is the outer key. With virtual-ness only as a tiebreak, a loud
/// virtual BSSID ranks above a real radio. The sort is stable, so access points
/// at the same level keep their scan order and do not swap places while the
/// user presses one.
///
/// `rssi` and `isVirtual` are parallel arrays of `n` WiFi candidates.
int orderCsiCandidates(const int8_t* rssi, const bool* isVirtual, int n,
                       uint8_t* order, int cap);

/// One place's radio view: the strongest access points it could hear.
struct RadioPrint {
    /// Sorted ascending, so two prints can be merged in one pass.
    uint32_t id[kRadioMaxAps]{};
    /// Measured level in dBm, stored absolute. The comparisons below make it
    /// relative.
    int8_t  rssi[kRadioMaxAps]{};
    uint8_t count = 0;
    bool    valid = false;
};

/// Returns an access point's weight in the comparison, from its level relative
/// to the capture's `referenceDbm`.
///
/// The weight is full at the reference and near zero forty decibels below it,
/// because distant access points appear and disappear on their own. It stays
/// above zero, so every access point that appeared counts.
///
/// A body in the way or a different holding angle lowers EVERY level together.
/// The relative scale keeps that from changing which access points the
/// comparison relies on.
float radioWeight(int rssiDbm, int referenceDbm);

/// Returns the reference level for the weighting, the mean of the
/// kRadioTopForRef strongest readings.
///
/// Keep the mean of the top three. With the single strongest reading, every
/// weight moves when that one router switches off. With the median, an
/// adjoining room scores HIGHER than a second visit to the same room.
int radioReferenceDbm(const RadioPrint& p);

/// Reduces a scan to a print of the strongest kRadioMaxAps, sorted. Returns
/// false and leaves the print invalid when fewer than kRadioMinAps answered.
bool buildRadioPrint(const uint32_t* ids, const int8_t* rssi, int n,
                     RadioPrint& out);

/// Returns the weighted overlap of two prints, 1 for identical and 0 for
/// nothing in common.
float radioSetSimilarity(const RadioPrint& a, const RadioPrint& b);

/// Returns the weighted r.m.s. level difference in dB over the access points
/// both captures saw. Each capture's own mean over those access points is
/// removed first.
///
/// Removing the mean turns the levels into a PATTERN, as RoomPrint does with a
/// spectrum. A body between the device and the routers shifts the mean and
/// leaves the pattern unchanged.
///
/// `shared` receives how many access points were common. With fewer than
/// kRadioMinShared the result is 0, meaning no answer. Check `shared`, or a
/// place in another building looks like a perfect level match.
float radioSignalDistance(const RadioPrint& a, const RadioPrint& b, int* shared);

// -----------------------------------------------------------------------------
enum class RadioAspect : uint8_t { Set, Signal, Count };
constexpr int kRadioAspectCount = static_cast<int>(RadioAspect::Count);

const char* radioAspectName(RadioAspect a);

enum class RadioVerdict : uint8_t {
    Unmeasured,   ///< the scan was not usable
    NoReference,  ///< no captures learned for this place
    TooFew,       ///< too few captures to have a scatter
    Match,        ///< the same access points in the same pattern
    Unsure,       ///< between kMatchSigma and kDifferSigma
    Different,    ///< a different set of access points
};

const char* radioVerdictName(RadioVerdict v);

/// One learned place, as the radio sees it.
///
/// Captures cannot be averaged into a mean access point set, so the scatter
/// differs from RoomReference's. The place's visits are compared with EACH
/// OTHER, and a new capture is judged against the spread of those pairwise
/// scores.
class RadioReference {
public:
    static constexpr int kMaxCaptures = 4;
    /// Two captures make one pair, and one pair has no scatter.
    static constexpr int kMinCaptures = 3;

    /// Floors on the scatter, in the units of each measure.
    ///
    /// The values are estimated and err high, like RoomReference's. A floor too
    /// high gives "unsure", which the user can recover from. A floor too low
    /// calls the right room "somewhere else".
    static constexpr float kSetSpreadFloor      = 0.06f;
    static constexpr float kSignalSpreadFloorDb = 3.0f;

    static constexpr float kMatchSigma  = 1.5f;
    static constexpr float kDifferSigma = 2.5f;

    void clear();
    bool add(const RadioPrint& p);

    int  count() const { return _n; }
    bool ready() const { return _n >= kMinCaptures; }
    const RadioPrint& at(int i) const;

    /// The mean and spread of the pairwise scores between this place's own
    /// visits. usedSpread() applies the floor.
    float selfMean(RadioAspect a) const;
    float selfSpread(RadioAspect a) const;
    float usedSpread(RadioAspect a) const;

    /// Returns how far `p` is from this place, in units of the place's own
    /// scatter. Returns zero when `p` is at least as close as the visits are to
    /// each other, when the place is not ready, or when no capture can be
    /// compared with `p`.
    float z(RadioAspect a, const RadioPrint& p) const;

    /// Returns true when the place is ready and `p` shares at least
    /// kRadioMinShared access points with one of its captures.
    bool signalUsable(const RadioPrint& p) const;

    /// Gives the mean level of `id` over the visits that heard it, and how many
    /// visits that was. Returns false when no visit heard it.
    ///
    /// The screen draws it as the grey line behind the live bars. That line
    /// shows WHY a capture scored what it did.
    bool meanFor(uint32_t id, float& dbm, int& seen) const;

    /// Returns how many access points a majority of this place's visits heard
    /// and `p` did not.
    int missingFrom(const RadioPrint& p) const;

    /// Returns what the two measures together say about `p`.
    ///
    /// Different also covers "same building, different corner". A pattern
    /// change large enough to fail the level test always moves the SET score
    /// too, because the weights come from the levels. Another spot in the same
    /// house scores nine or ten sigma on the set alone.
    RadioVerdict judge(const RadioPrint& p) const;

private:
    /// Returns the similarity or distance between two captures for aspect `a`.
    static float measure(RadioAspect a, const RadioPrint& x, const RadioPrint& y,
                         bool* usable);

    RadioPrint _captures[kMaxCaptures]{};
    int        _n = 0;
};

/// Returns the index in `places` this capture belongs to, or -1 if none can
/// answer.
///
/// Places are ranked on the SET measure. `margin` receives the winner's lead
/// over the runner-up in the same units, so a caller can refuse to name a room
/// that won narrowly.
int bestRadioPlace(const RadioReference* places, int n, const RadioPrint& p,
                   float* bestZ, float* margin);

/// The margin reported when only one place could answer. The lead then has no
/// finite value, as with kRoomLoneMargin.
constexpr float kRadioLoneMargin = 1000.0f;

/// Below this margin the capture cannot separate the winner from the runner-up.
constexpr float kRadioAmbiguousMargin = 0.75f;

}  // namespace sd
