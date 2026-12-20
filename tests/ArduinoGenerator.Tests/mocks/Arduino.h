#pragma once

#include <ArduinoCommon.h>

inline void noInterrupts() {}
inline void interrupts() {}
inline void yield() {}

#if SC_PLATFORM_ESP8266
struct MockEsp8266 {
    void wdtFeed() {}
};
inline MockEsp8266 ESP;
#endif
