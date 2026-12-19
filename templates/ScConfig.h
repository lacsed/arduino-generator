#pragma once

#if !defined(SC_NO_GENERATED_CONFIG) && defined(__has_include)
#if __has_include("ScGeneratedConfig.h")
#include "ScGeneratedConfig.h"
#endif
#endif

#include <stdint.h>

#ifndef SC_NUM_EVENTS
#define SC_NUM_EVENTS 8U
#endif
#define SC_SIZE_VECTOR(n) (((n) == 0U) ? 1U : (((n) + 7U) / 8U))
#define SC_EVENT_BYTES SC_SIZE_VECTOR(SC_NUM_EVENTS)

#ifndef SC_MAX_STATES
#define SC_MAX_STATES 255U
#endif
#ifndef SC_EVENT_QUEUE_CAPACITY
#define SC_EVENT_QUEUE_CAPACITY 16U
#endif
#ifndef SC_MAX_TRANSITIONS_PER_CYCLE
#define SC_MAX_TRANSITIONS_PER_CYCLE 1U
#endif
#ifndef SC_DEFAULT_DEBOUNCE_MS
#define SC_DEFAULT_DEBOUNCE_MS 20U
#endif

#if SC_NUM_EVENTS <= 255U
typedef uint8_t ScEventId;
#else
typedef uint16_t ScEventId;
#endif
#if SC_MAX_STATES <= 255U
typedef uint8_t ScStateId;
#else
typedef uint16_t ScStateId;
#endif

#ifdef __AVR__
#include <avr/pgmspace.h>
#define SC_PROGMEM PROGMEM
#define SC_READ_BYTE(addr) pgm_read_byte(addr)
#define SC_READ_WORD(addr) pgm_read_word(addr)
#else
#define SC_PROGMEM
#define SC_READ_BYTE(addr) (*(const uint8_t*)(addr))
#define SC_READ_WORD(addr) (*(const uint16_t*)(addr))
#endif

#ifdef ESP32
#define SC_IRAM_ATTR IRAM_ATTR
#else
#define SC_IRAM_ATTR
#endif
