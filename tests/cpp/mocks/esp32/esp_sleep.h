#pragma once

#include <stdint.h>

constexpr int ESP_OK = 0;
inline uint64_t mockWakeupUs = 0;
inline unsigned mockSleepCalls = 0;
inline int esp_sleep_enable_timer_wakeup(uint64_t us) {
    mockWakeupUs = us;
    return ESP_OK;
}
inline int esp_light_sleep_start() {
    ++mockSleepCalls;
    return ESP_OK;
}
