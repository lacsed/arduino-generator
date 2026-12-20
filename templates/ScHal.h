#pragma once

#include "ScConfig.h"

#if SC_PLATFORM_AVR
#include "ScHalAvr.h"
#elif SC_PLATFORM_ESP8266
#include "ScHalEsp8266.h"
#elif SC_PLATFORM_ESP32
#include "ScHalEsp32.h"
#elif SC_PLATFORM_ARDUINO_GENERIC
#include "ScHalArduinoGeneric.h"
#elif defined(SC_HOST_HAL_HEADER)
#include SC_HOST_HAL_HEADER
#else
// Single-threaded simulation. A test can drive pins and advance time directly.
struct ScHostHal {
    uint64_t micros;
    bool pins[256];
    unsigned criticalDepth;
    uint32_t watchdogResets;
};

inline ScHostHal& scHostHal() {
    static ScHostHal state{};
    return state;
}

inline void scHalInit() { scHostHal() = ScHostHal{}; }
inline uint32_t scHalMillis() { return static_cast<uint32_t>(scHostHal().micros / 1000U); }
inline uint32_t scHalMicros() { return static_cast<uint32_t>(scHostHal().micros); }
inline bool scHalReadDigital(uint8_t pin) { return scHostHal().pins[pin]; }
inline void scHalWriteDigital(uint8_t pin, bool level) { scHostHal().pins[pin] = level; }
inline void scHalCriticalEnter() { ++scHostHal().criticalDepth; }
inline void scHalCriticalExit() {
    if (scHostHal().criticalDepth) --scHostHal().criticalDepth;
}
inline void scHalWatchdogReset() { ++scHostHal().watchdogResets; }
inline void scHalDelayMs(uint32_t ms) { scHostHal().micros += ms * 1000ULL; }
inline void scHalLightSleepMs(uint32_t ms) { scHalDelayMs(ms); }
#endif
