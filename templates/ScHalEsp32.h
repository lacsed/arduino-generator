#pragma once

#include "ScConfig.h"

#if defined(ESP32) || defined(SC_TARGET_ESP32)
#include <Arduino.h>
#include <esp_sleep.h>
#include <esp_task_wdt.h>
#include <freertos/FreeRTOS.h>

inline void scHalInit() {}
inline uint32_t scHalMillis() { return millis(); }
inline uint32_t scHalMicros() { return micros(); }
inline bool scHalReadDigital(uint8_t pin) { return digitalRead(pin) == HIGH; }
inline void scHalWriteDigital(uint8_t pin, bool level) { digitalWrite(pin, level ? HIGH : LOW); }

inline portMUX_TYPE* scHalMux() {
    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    return &mux;
}

inline void scHalCriticalEnter() { portENTER_CRITICAL(scHalMux()); }
inline void scHalCriticalExit() { portEXIT_CRITICAL(scHalMux()); }
inline void scHalWatchdogReset() { esp_task_wdt_reset(); }
inline void scHalDelayMs(uint32_t ms) { delay(ms); }
inline void scHalLightSleepMs(uint32_t ms) {
    if (!ms) return;
    if (esp_sleep_enable_timer_wakeup(ms * 1000ULL) == ESP_OK && esp_light_sleep_start() == ESP_OK) {
        return;
    }
    scHalDelayMs(ms);
}
#endif
