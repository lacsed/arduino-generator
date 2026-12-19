#pragma once

#include <stdint.h>
#include <string.h>

#define PROGMEM

inline uint8_t pgm_read_byte(const void* addr) {
    return *static_cast<const uint8_t*>(addr);
}

inline uint16_t pgm_read_word(const void* addr) {
    uint16_t word;
    memcpy(&word, addr, sizeof(word));
    return word;
}
