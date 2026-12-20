#pragma once

#include "ScConfig.h"

enum class ScTriggerMode : uint8_t { Rising = 0, Falling = 1, LevelHigh = 2, LevelLow = 3 };
enum ScBootPolicy : uint8_t {
    SC_BOOT_IGNORE_UNTIL_RELEASED = 0,
    SC_BOOT_EMIT_IF_ACTIVE = 1,
    SC_BOOT_FAULT_IF_ACTIVE = 2
};

struct ScInputChannel {
    uint32_t lastChangeMs;
    uint16_t debounceMs;
    ScTriggerMode mode;
    bool stableState;
    bool lastRawState;
    bool initialized;
    bool pending;
    ScBootPolicy bootPolicy;
    bool bootFault;
    bool waitingForRelease;
};

inline bool scInputActive(ScTriggerMode mode, bool level) {
    return (mode == ScTriggerMode::Rising || mode == ScTriggerMode::LevelHigh) ? level : !level;
}

inline void scInputInit(ScInputChannel& ch, ScTriggerMode mode, uint16_t debounceMs,
                        bool initialLevel = false, uint32_t nowMs = 0,
                        ScBootPolicy bootPolicy = SC_BOOT_IGNORE_UNTIL_RELEASED) {
    const bool active = scInputActive(mode, initialLevel);
    ch = {nowMs, debounceMs, mode, initialLevel, initialLevel, true,
          active && bootPolicy == SC_BOOT_EMIT_IF_ACTIVE, bootPolicy,
          active && bootPolicy == SC_BOOT_FAULT_IF_ACTIVE,
          active && bootPolicy != SC_BOOT_EMIT_IF_ACTIVE};
}

inline bool scInputHasBootFault(const ScInputChannel& ch) { return ch.bootFault; }

inline bool scInputUpdate(ScInputChannel& ch, bool rawLevel, uint32_t nowMs) {
    if (!ch.initialized) scInputInit(ch, ch.mode, ch.debounceMs, rawLevel, nowMs, ch.bootPolicy);
    if (rawLevel != ch.lastRawState) {
        ch.lastRawState = rawLevel;
        ch.lastChangeMs = nowMs;
    }
    const uint32_t elapsed = nowMs - ch.lastChangeMs;
    const bool changed = rawLevel != ch.stableState && elapsed >= ch.debounceMs;
    if (changed) ch.stableState = rawLevel;

    // A held level must not synthesize an event on the first poll after boot.
    if (ch.waitingForRelease) {
        if (changed) ch.waitingForRelease = false;
        return false;
    }

    switch (ch.mode) {
        case ScTriggerMode::Rising:    return changed && ch.stableState;
        case ScTriggerMode::Falling:   return changed && !ch.stableState;
        case ScTriggerMode::LevelHigh: return ch.stableState;
        case ScTriggerMode::LevelLow:  return !ch.stableState;
    }
    return false;
}

// Keep tracking the debounced level even while retrying a full queue.
inline bool scInputPollEdge(ScInputChannel& ch, bool rawLevel, uint32_t nowMs) {
    if (scInputUpdate(ch, rawLevel, nowMs)) ch.pending = true;
    return ch.pending;
}

inline void scInputAckEdge(ScInputChannel& ch) { ch.pending = false; }
