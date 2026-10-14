#pragma once
// -----------------------------------------------------------------------------
//  WifiQr: builds the QR payload a phone camera offers to join as a network.
//
//  iOS and Android cameras read this de-facto format without an app:
//
//      WIFI:T:WPA;S:<ssid>;P:<key>;;
//
//  Semicolons separate the parts and colons introduce them. The characters
//  `\`, `;`, `,`, `:` and `"` in an SSID or key are backslash-escaped. The
//  fixed SSID and the letter-and-digit key contain none of them today. Keep the
//  escaping, or a later change to either could make the QR silently encode
//  another network.
//
//  The code makes no hardware calls and is unit-tested on the host.
// -----------------------------------------------------------------------------
#include <cstddef>

namespace sd {

/// The longest payload built. It is well past what an SSID and a WPA2 key
/// need, even fully escaped, and keeps the QR inside version 3.
constexpr size_t kWifiQrMax = 96;

/// Builds the payload into `out`, NUL-terminated, and returns its length.
///
/// A `pass` shorter than the eight characters WPA2 requires means an open
/// network, encoded `T:nopass` with no key. RadioService applies the same test
/// to the same string, so the QR always matches the network.
///
/// When the payload does not fit, it returns 0 and writes an empty string. It
/// never encodes a truncated network.
size_t wifiQrPayload(const char* ssid, const char* pass, char* out, size_t cap);

}  // namespace sd
