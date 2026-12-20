#pragma once

#include "ScConfig.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// Flash rows always contain SC_EVENT_BYTES, least-significant byte first.
// {{0x05}} initializes the first word on 32-bit targets. For larger masks
// supply one initializer per word, or use scMaskFromBytes or scMaskFromProgmem.
#if SC_ARCH_32BIT
#define SC_EVENT_WORDS (((SC_NUM_EVENTS) == 0U) ? 1U : (((SC_NUM_EVENTS) + 31U) / 32U))
using ScMaskUnit = uint32_t;
constexpr size_t scMaskUnits = SC_EVENT_WORDS;
struct ScEventMask {
    union {
        uint32_t words[SC_EVENT_WORDS];
        uint8_t bytes[SC_EVENT_BYTES];  // Legacy byte view on little-endian targets.
    };
    ScMaskUnit& operator[](size_t i) { return words[i]; }
    ScMaskUnit operator[](size_t i) const { return words[i]; }
};
#else
using ScMaskUnit = uint8_t;
constexpr size_t scMaskUnits = SC_EVENT_BYTES;
struct ScEventMask {
    uint8_t bytes[SC_EVENT_BYTES];
    ScMaskUnit& operator[](size_t i) { return bytes[i]; }
    ScMaskUnit operator[](size_t i) const { return bytes[i]; }
};
#endif
constexpr size_t scMaskUnitBits = sizeof(ScMaskUnit) * 8U;
typedef ScEventMask Event;

inline void scMaskZero(ScEventMask& mask) {
    for (size_t i = 0; i < scMaskUnits; ++i) mask[i] = 0;
}

template <typename Unit>
inline Unit scMaskValidUnit(size_t index, size_t numEvents) {
    constexpr size_t width = sizeof(Unit) * 8U;
    if (numEvents > SC_NUM_EVENTS) numEvents = SC_NUM_EVENTS;
    if (index < numEvents / width) return static_cast<Unit>(~Unit{0});
    if (index > numEvents / width) return 0;
    return static_cast<Unit>((Unit{1} << (numEvents % width)) - 1U);
}

inline uint8_t scMaskValidBits(size_t byteIndex, size_t numEvents) {
    return scMaskValidUnit<uint8_t>(byteIndex, numEvents);
}

inline void scMaskFillAll(ScEventMask& mask, size_t numEvents = SC_NUM_EVENTS) {
    for (size_t i = 0; i < scMaskUnits; ++i) mask[i] = scMaskValidUnit<ScMaskUnit>(i, numEvents);
}

inline bool scMaskIsZero(const ScEventMask& mask) {
    for (size_t i = 0; i < scMaskUnits; ++i) {
        if (mask[i]) return false;
    }
    return true;
}

inline bool scMaskEqual(const ScEventMask& a, const ScEventMask& b) {
    for (size_t i = 0; i < scMaskUnits; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

inline bool scMaskGetBit(const ScEventMask& mask, size_t index) {
    const size_t count = SC_NUM_EVENTS;
    if (index >= count) return false;
    const ScMaskUnit bit = ScMaskUnit{1} << (index % scMaskUnitBits);
    return (mask[index / scMaskUnitBits] & bit) != 0;
}

inline void scMaskSetBit(ScEventMask& mask, size_t index, bool value = true) {
    const size_t count = SC_NUM_EVENTS;
    if (index >= count) return;
    const ScMaskUnit bit = ScMaskUnit{1} << (index % scMaskUnitBits);
    ScMaskUnit& slot = mask[index / scMaskUnitBits];
    if (value) slot |= bit;
    else slot &= static_cast<ScMaskUnit>(~bit);
}

inline bool scMaskFindNextSetBit(const ScEventMask& mask, size_t startIndex, size_t& outIndex) {
    const size_t count = SC_NUM_EVENTS;
    if (startIndex >= count) return false;
    size_t i = startIndex / scMaskUnitBits;
    ScMaskUnit bits = mask[i] & (static_cast<ScMaskUnit>(-1) << (startIndex % scMaskUnitBits));
    while (!bits) {
        if (++i == scMaskUnits) return false;
        bits = mask[i];
    }
#if defined(__GNUC__) || defined(__clang__)
    const size_t offset = __builtin_ctz(bits);
#else
    size_t offset = 0;
    while (!(bits & 1U)) {
        bits >>= 1U;
        ++offset;
    }
#endif
    const size_t index = i * scMaskUnitBits + offset;
    if (index >= count) return false;  // Ignore unused bits in the last unit.
    outIndex = index;
    return true;
}

inline void scMaskAnd(ScEventMask& out, const ScEventMask& a, const ScEventMask& b) {
    for (size_t i = 0; i < scMaskUnits; ++i) out[i] = a[i] & b[i];
}

inline void scMaskOr(ScEventMask& out, const ScEventMask& a, const ScEventMask& b) {
    for (size_t i = 0; i < scMaskUnits; ++i) out[i] = a[i] | b[i];
}

inline void scMaskNot(ScEventMask& out, const ScEventMask& a, size_t numEvents = SC_NUM_EVENTS) {
    for (size_t i = 0; i < scMaskUnits; ++i) {
        out[i] = ~a[i] & scMaskValidUnit<ScMaskUnit>(i, numEvents);
    }
}

inline void scMaskCopy(ScEventMask& dst, const ScEventMask& src) {
    dst = src;
}

template <bool FromFlash>
inline void scMaskLoadBytes(ScEventMask& dst, const uint8_t* bytes) {
    size_t pos = 0;
    for (size_t i = 0; i < scMaskUnits; ++i) {
        ScMaskUnit unit = 0;
        for (size_t j = 0; j < sizeof(unit) && pos < SC_EVENT_BYTES; ++j, ++pos) {
            const ScMaskUnit value = FromFlash ? SC_READ_BYTE(bytes + pos) : bytes[pos];
            unit |= value << (8U * j);
        }
        dst[i] = unit;
    }
}

inline void scMaskFromBytes(ScEventMask& dst, const uint8_t* bytes) {
    scMaskLoadBytes<false>(dst, bytes);
}

inline void scMaskFromProgmem(ScEventMask& dst, const uint8_t* progmemBytes) {
    scMaskLoadBytes<true>(dst, progmemBytes);
}
