#pragma once

#include "ScConfig.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

struct ScEventMask {
    uint8_t bytes[SC_EVENT_BYTES];
};
typedef ScEventMask Event;

inline void scMaskZero(ScEventMask& mask) {
    for (size_t i = 0; i < SC_EVENT_BYTES; ++i) mask.bytes[i] = 0;
}

// Restrict both complements and fills to real events, including a partial byte.
inline uint8_t scMaskValidBits(size_t byteIndex, size_t numEvents) {
    if (numEvents > SC_NUM_EVENTS) numEvents = SC_NUM_EVENTS;
    if (byteIndex < (numEvents >> 3)) return 0xffU;
    if (byteIndex > (numEvents >> 3)) return 0;
    return static_cast<uint8_t>((1U << (numEvents & 7U)) - 1U);
}

inline void scMaskFillAll(ScEventMask& mask, size_t numEvents = SC_NUM_EVENTS) {
    for (size_t i = 0; i < SC_EVENT_BYTES; ++i) mask.bytes[i] = scMaskValidBits(i, numEvents);
}

inline bool scMaskIsZero(const ScEventMask& mask) {
    for (size_t i = 0; i < SC_EVENT_BYTES; ++i) {
        if (mask.bytes[i]) return false;
    }
    return true;
}

inline bool scMaskEqual(const ScEventMask& a, const ScEventMask& b) {
    for (size_t i = 0; i < SC_EVENT_BYTES; ++i) {
        if (a.bytes[i] != b.bytes[i]) return false;
    }
    return true;
}

inline bool scMaskGetBit(const ScEventMask& mask, size_t index) {
    const size_t count = SC_NUM_EVENTS;
    if (index >= count) return false;
    const uint8_t bit = static_cast<uint8_t>(1U << (index & 7U));
    return (mask.bytes[index >> 3] & bit) != 0;
}

inline void scMaskSetBit(ScEventMask& mask, size_t index, bool value = true) {
    const size_t count = SC_NUM_EVENTS;
    if (index >= count) return;
    const uint8_t bit = static_cast<uint8_t>(1U << (index & 7U));
    uint8_t& slot = mask.bytes[index >> 3];
    if (value) slot |= bit;
    else slot &= static_cast<uint8_t>(~bit);
}

inline void scMaskAnd(ScEventMask& out, const ScEventMask& a, const ScEventMask& b) {
    for (size_t i = 0; i < SC_EVENT_BYTES; ++i) out.bytes[i] = a.bytes[i] & b.bytes[i];
}

inline void scMaskOr(ScEventMask& out, const ScEventMask& a, const ScEventMask& b) {
    for (size_t i = 0; i < SC_EVENT_BYTES; ++i) out.bytes[i] = a.bytes[i] | b.bytes[i];
}

inline void scMaskNot(ScEventMask& out, const ScEventMask& a, size_t numEvents = SC_NUM_EVENTS) {
    for (size_t i = 0; i < SC_EVENT_BYTES; ++i) {
        out.bytes[i] = static_cast<uint8_t>(~a.bytes[i]) & scMaskValidBits(i, numEvents);
    }
}

inline void scMaskCopy(ScEventMask& dst, const ScEventMask& src) {
    dst = src;
}

inline void scMaskFromProgmem(ScEventMask& dst, const uint8_t* progmemBytes) {
    for (size_t i = 0; i < SC_EVENT_BYTES; ++i) dst.bytes[i] = SC_READ_BYTE(progmemBytes + i);
}
