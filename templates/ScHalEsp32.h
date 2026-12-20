#pragma once

#include "ScConfig.h"

#if SC_PLATFORM_ESP32
#include <Arduino.h>
#include <esp_sleep.h>
#include <esp_task_wdt.h>
#include <freertos/FreeRTOS.h>
#if defined(SC_WAKEUP_GPIO_PIN) && !(SC_HAS_USB_CDC && SC_AVOID_SLEEP_WITH_USB_CDC)
#include <driver/gpio.h>
#endif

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
#if !(SC_HAS_USB_CDC && SC_AVOID_SLEEP_WITH_USB_CDC)
#ifdef SC_WAKEUP_GPIO_PIN
    // Configure the pin as an active-low input in the sketch.
    if (gpio_wakeup_enable(static_cast<gpio_num_t>(SC_WAKEUP_GPIO_PIN), GPIO_INTR_LOW_LEVEL) != ESP_OK ||
        esp_sleep_enable_gpio_wakeup() != ESP_OK) {
        scHalDelayMs(ms);
        return;
    }
#endif
    if (esp_sleep_enable_timer_wakeup(ms * 1000ULL) == ESP_OK && esp_light_sleep_start() == ESP_OK) {
        return;
    }
#endif
    scHalDelayMs(ms);
}
#endif
