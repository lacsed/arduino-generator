#pragma once

#include <Arduino.h>

constexpr uint8_t SLEEP_MODE_IDLE = 0;
inline void set_sleep_mode(uint8_t) {}
inline void sleep_mode() { delay(1); }  // Wake on the next simulated timer tick.
