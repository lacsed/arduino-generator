#pragma once

#include "../ArduinoCommon.h"

inline uint32_t mockYieldCount = 0;
inline bool mockInterruptsEnabled = true;
inline void yield() { ++mockYieldCount; }
inline void noInterrupts() { mockInterruptsEnabled = false; }
inline void interrupts() { mockInterruptsEnabled = true; }
