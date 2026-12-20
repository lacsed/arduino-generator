#pragma once

#include <stdint.h>

constexpr uint8_t SREG_I = 7;
inline volatile uint8_t& mockSreg() {
    static volatile uint8_t reg = 1U << SREG_I;
    return reg;
}
#define SREG (mockSreg())
inline bool bit_is_set(uint8_t reg, uint8_t bit) { return (reg & (1U << bit)) != 0; }
inline void cli() { SREG &= ~(1U << SREG_I); }
inline void sei() { SREG |= 1U << SREG_I; }
