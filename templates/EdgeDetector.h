#pragma once

#include "ScConfig.h"

enum class ScTriggerMode : uint8_t { Rising = 0, Falling = 1, LevelHigh = 2, LevelLow = 3 };

struct ScInputChannel {
    bool stableState;
    bool lastRawState;
    bool initialized;
    uint32_t lastChangeMs;
    uint16_t debounceMs;
    ScTriggerMode mode;
};

inline void scInputInit(ScInputChannel& ch, ScTriggerMode mode, uint16_t debounceMs,
                        bool initialLevel = false, uint32_t nowMs = 0) {
    ch = {initialLevel, initialLevel, true, nowMs, debounceMs, mode};
}

inline bool scInputUpdate(ScInputChannel& ch, bool rawLevel, uint32_t nowMs) {
    if (!ch.initialized) scInputInit(ch, ch.mode, ch.debounceMs, rawLevel, nowMs);
    if (rawLevel != ch.lastRawState) {
        ch.lastRawState = rawLevel;
        ch.lastChangeMs = nowMs;
    }
    const uint32_t elapsed = nowMs - ch.lastChangeMs;
    const bool changed = rawLevel != ch.stableState && elapsed >= ch.debounceMs;
    if (changed) ch.stableState = rawLevel;

    switch (ch.mode) {
        case ScTriggerMode::Rising:    return changed && ch.stableState;
        case ScTriggerMode::Falling:   return changed && !ch.stableState;
        case ScTriggerMode::LevelHigh: return ch.stableState;
        case ScTriggerMode::LevelLow:  return !ch.stableState;
    }
    return false;
}
