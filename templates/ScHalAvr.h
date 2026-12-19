#pragma once

#include "ScConfig.h"

#if defined(__AVR__) || defined(SC_TARGET_AVR)
#include <Arduino.h>
#include <avr/interrupt.h>
#include <avr/sleep.h>
#include <avr/wdt.h>

inline void scHalInit() {}
inline uint32_t scHalMillis() { return millis(); }
inline uint32_t scHalMicros() { return micros(); }
inline bool scHalReadDigital(uint8_t pin) { return digitalRead(pin) == HIGH; }
inline void scHalWriteDigital(uint8_t pin, bool level) { digitalWrite(pin, level ? HIGH : LOW); }

struct ScAvrCriticalState {
    uint8_t saved;
    uint8_t depth;
};

inline ScAvrCriticalState& scAvrCriticalState() {
    static ScAvrCriticalState state{};
    return state;
}

inline void scHalCriticalEnter() {
    const uint8_t saved = SREG;
    cli();
    ScAvrCriticalState& state = scAvrCriticalState();
    if (state.depth++ == 0) state.saved = saved;
}

inline void scHalCriticalExit() {
    ScAvrCriticalState& state = scAvrCriticalState();
    if (state.depth && --state.depth == 0) SREG = state.saved;
}

inline void scHalWatchdogReset() { wdt_reset(); }
inline void scHalDelayMs(uint32_t ms) { delay(ms); }
inline void scHalLightSleepMs(uint32_t ms) {
    // In idle mode Arduino's timer interrupt continues to advance millis().
    if (!bit_is_set(SREG, SREG_I)) return;
    const uint32_t start = scHalMillis();
    set_sleep_mode(SLEEP_MODE_IDLE);
    while (scHalMillis() - start < ms) sleep_mode();
}
#endif
