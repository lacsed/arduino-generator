#pragma once

#include "../ArduinoCommon.h"
#include <pgmspace.h>

#define IRAM_ATTR

struct MockEsp8266Class {
    uint32_t wdtFeeds = 0;
    void wdtFeed() { ++wdtFeeds; }
};

inline MockEsp8266Class ESP;
inline uint32_t mockYieldCount = 0;
inline bool mockInterruptsEnabled = true;
inline void yield() { ++mockYieldCount; }
inline void noInterrupts() { mockInterruptsEnabled = false; }
inline void interrupts() { mockInterruptsEnabled = true; }
