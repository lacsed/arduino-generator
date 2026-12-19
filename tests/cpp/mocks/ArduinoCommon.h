#pragma once

#include <stdint.h>

constexpr uint8_t LOW = 0;
constexpr uint8_t HIGH = 1;
inline uint8_t mockPins[256]{};
inline uint32_t mockMillis = 0;

inline uint32_t millis() { return mockMillis; }
inline uint32_t micros() { return mockMillis * 1000U; }
inline void delay(uint32_t ms) { mockMillis += ms; }
inline int digitalRead(uint8_t pin) { return mockPins[pin]; }
inline void digitalWrite(uint8_t pin, uint8_t level) { mockPins[pin] = level; }
