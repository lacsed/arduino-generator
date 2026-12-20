#pragma once

#include "ScConfig.h"

#if SC_PLATFORM_ESP8266
#include "ScHalArduinoGeneric.h"

inline void scHalWatchdogReset() {
    ESP.wdtFeed();
    yield();
}
#endif
