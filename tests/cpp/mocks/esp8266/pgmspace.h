#pragma once

#include <stdint.h>
#define PROGMEM
inline uint8_t pgm_read_byte(const void* addr) { return *static_cast<const uint8_t*>(addr); }
inline uint16_t pgm_read_word(const void* addr) { return *static_cast<const uint16_t*>(addr); }
inline uint32_t pgm_read_dword(const void* addr) { return *static_cast<const uint32_t*>(addr); }
