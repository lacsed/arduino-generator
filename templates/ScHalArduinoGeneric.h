#pragma once

#include "ScConfig.h"

#if SC_PLATFORM_ARDUINO_GENERIC || SC_PLATFORM_ESP8266
#include <Arduino.h>

inline void scHalInit() {}
inline uint32_t scHalMillis() { return millis(); }
inline uint32_t scHalMicros() { return micros(); }
inline bool scHalReadDigital(uint8_t pin) { return digitalRead(pin) == HIGH; }
inline void scHalWriteDigital(uint8_t pin, bool level) { digitalWrite(pin, level ? HIGH : LOW); }

#if SC_PLATFORM_ARDUINO_GENERIC || !defined(__XTENSA__)
// Single-core fallback: only foreground code may re-enable interrupts.
inline unsigned& scHalCriticalDepth() {
    static unsigned depth = 0;
    return depth;
}

inline void scHalCriticalEnter() {
    unsigned& depth = scHalCriticalDepth();
    if (!depth) noInterrupts();
    ++depth;
}

inline void scHalCriticalExit() {
    unsigned& depth = scHalCriticalDepth();
    if (depth && --depth == 0) interrupts();
}
#endif

#if SC_PLATFORM_ARDUINO_GENERIC
inline void scHalWatchdogReset() { yield(); }
#endif
inline void scHalDelayMs(uint32_t ms) { delay(ms); }
inline void scHalLightSleepMs(uint32_t ms) { scHalDelayMs(ms); }
#endif
