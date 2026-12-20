#pragma once

#include <stdint.h>

constexpr uint8_t LOW = 0;
constexpr uint8_t HIGH = 1;
// Function-local statics share the simulated board across translation units in C++11.
inline uint8_t* mockPins() {
    static uint8_t pins[256]{};
    return pins;
}
inline uint32_t& mockMillis() {
    static uint32_t now = 0;
    return now;
}

inline uint32_t millis() { return mockMillis(); }
inline uint32_t micros() { return mockMillis() * 1000U; }
inline void delay(uint32_t ms) { mockMillis() += ms; }
inline int digitalRead(uint8_t pin) { return mockPins()[pin]; }
inline void digitalWrite(uint8_t pin, uint8_t level) { mockPins()[pin] = level; }
