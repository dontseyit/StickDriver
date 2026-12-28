#include "mathx/SensorMath.h"

#include <cmath>

namespace sd::mathx {

// -----------------------------------------------------------------------------
//  SHT3x
// -----------------------------------------------------------------------------
uint8_t sht3xCrc(const uint8_t* data, size_t len) {
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x80) ? static_cast<uint8_t>((crc << 1) ^ 0x31)
                               : static_cast<uint8_t>(crc << 1);
        }
    }
    return crc;
}

// -----------------------------------------------------------------------------
//  QMP6988
//
//  M5Stack's M5Unit-ENV driver rearranged into functions, with the arithmetic
//  unchanged. M5Unit-ENV is under the MIT licence, Copyright (c) 2021 M5Stack.
//  Keep every shift as it is. The Q formats keep each 64-bit
//  intermediate in range, and the divisions by 32767 are part of the sensor's
//  calibration.
// -----------------------------------------------------------------------------
namespace {

/// Sign-extend a 20-bit field held in the low bits of a 32-bit word.
int32_t signExtend20(uint32_t v) {
    return static_cast<int32_t>(v << 12) >> 12;
}

int16_t be16(const uint8_t* p) {
    return static_cast<int16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

}  // namespace

void qmp6988Calibrate(const uint8_t raw[kQmp6988CalBytes], Qmp6988Cal& out) {
    // a0 and b00 are 20-bit values split across three bytes, sharing the two
    // nibbles of byte 24.
    const int32_t coeA0 = signExtend20((static_cast<uint32_t>(raw[18]) << 12) |
                                       (static_cast<uint32_t>(raw[19]) << 4) |
                                       (raw[24] & 0x0F));
    const int32_t coeB00 = signExtend20((static_cast<uint32_t>(raw[0]) << 12) |
                                        (static_cast<uint32_t>(raw[1]) << 4) |
                                        ((raw[24] & 0xF0) >> 4));

    const int16_t coeA1  = be16(&raw[20]);
    const int16_t coeA2  = be16(&raw[22]);
    const int16_t coeBt1 = be16(&raw[2]);
    const int16_t coeBt2 = be16(&raw[4]);
    const int16_t coeBp1 = be16(&raw[6]);
    const int16_t coeB11 = be16(&raw[8]);
    const int16_t coeBp2 = be16(&raw[10]);
    const int16_t coeB12 = be16(&raw[12]);
    const int16_t coeB21 = be16(&raw[14]);
    const int16_t coeBp3 = be16(&raw[16]);

    out.a0  = coeA0;   // 20Q4
    out.b00 = coeB00;  // 20Q4

    out.a1 = 3608L * static_cast<int32_t>(coeA1) - 1731677965L;
    out.a2 = 16889L * static_cast<int32_t>(coeA2) - 87619360L;

    out.bt1 = 2982LL * static_cast<int64_t>(coeBt1) + 107370906LL;
    out.bt2 = 329854LL * static_cast<int64_t>(coeBt2) + 108083093LL;
    out.bp1 = 19923LL * static_cast<int64_t>(coeBp1) + 1133836764LL;
    out.b11 = 2406LL * static_cast<int64_t>(coeB11) + 118215883LL;
    out.bp2 = 3079LL * static_cast<int64_t>(coeBp2) - 181579595LL;
    out.b12 = 6846LL * static_cast<int64_t>(coeB12) + 85590281LL;
    out.b21 = 13836LL * static_cast<int64_t>(coeB21) + 79333336LL;
    out.bp3 = 2915LL * static_cast<int64_t>(coeBp3) + 157155561LL;
}

int16_t qmp6988CompensateT(const Qmp6988Cal& c, int32_t dt) {
    int64_t wk1 = static_cast<int64_t>(c.a1) * static_cast<int64_t>(dt);
    int64_t wk2 = (static_cast<int64_t>(c.a2) * static_cast<int64_t>(dt)) >> 14;
    wk2         = (wk2 * static_cast<int64_t>(dt)) >> 10;
    wk2         = ((wk1 + wk2) / 32767) >> 19;
    return static_cast<int16_t>((c.a0 + wk2) >> 4);
}

int32_t qmp6988CompensateP(const Qmp6988Cal& c, int32_t dp, int16_t tx) {
    const int64_t t = static_cast<int64_t>(tx);
    const int64_t p = static_cast<int64_t>(dp);

    int64_t wk1 = c.bt1 * t;
    int64_t wk2 = (c.bp1 * p) >> 5;
    wk1 += wk2;

    wk2           = (c.bt2 * t) >> 1;
    wk2           = (wk2 * t) >> 8;
    int64_t wk3   = wk2;

    wk2 = (c.b11 * t) >> 4;
    wk2 = (wk2 * p) >> 1;
    wk3 += wk2;

    wk2 = (c.bp2 * p) >> 13;
    wk2 = (wk2 * p) >> 1;
    wk3 += wk2;

    wk1 += wk3 >> 14;

    wk2 = c.b12 * t;
    wk2 = (wk2 * t) >> 22;
    wk2 = (wk2 * p) >> 1;
    wk3 = wk2;

    wk2 = (c.b21 * t) >> 6;
    wk2 = (wk2 * p) >> 23;
    wk2 = (wk2 * p) >> 1;
    wk3 += wk2;

    wk2 = (c.bp3 * p) >> 12;
    wk2 = (wk2 * p) >> 23;
    wk2 = wk2 * p;
    wk3 += wk2;

    wk1 += wk3 >> 15;
    wk1 /= 32767L;
    wk1 >>= 11;
    wk1 += c.b00;
    return static_cast<int32_t>(wk1);
}

float qmp6988AltitudeM(float pressurePa, float tempC, float seaLevelPa) {
    if (pressurePa <= 0.0f || seaLevelPa <= 0.0f) return 0.0f;
    return (std::pow(seaLevelPa / pressurePa, 1.0f / 5.257f) - 1.0f) *
           (tempC + 273.15f) / 0.0065f;
}

}  // namespace sd::mathx
