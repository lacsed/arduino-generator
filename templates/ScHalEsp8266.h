#pragma once

#include "ScConfig.h"

#if SC_PLATFORM_ESP8266
#include "ScHalArduinoGeneric.h"

#ifdef __XTENSA__
struct ScEsp8266CriticalState {
    uint32_t saved;
    unsigned depth;
};

inline ScEsp8266CriticalState& scEsp8266CriticalState() {
    static ScEsp8266CriticalState state{};
    return state;
}

inline void scHalCriticalEnter() {
    const uint32_t saved = xt_rsil(15);
    ScEsp8266CriticalState& state = scEsp8266CriticalState();
    if (state.depth++ == 0) state.saved = saved;
}

inline void scHalCriticalExit() {
    ScEsp8266CriticalState& state = scEsp8266CriticalState();
    if (state.depth && --state.depth == 0) xt_wsr_ps(state.saved);
}
#endif

inline void scHalWatchdogReset() {
    ESP.wdtFeed();
    yield();
}
#endif
