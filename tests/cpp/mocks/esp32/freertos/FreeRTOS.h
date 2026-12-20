#pragma once

#include <stdint.h>

using BaseType_t = int;
using UBaseType_t = unsigned;
using TickType_t = uint32_t;
constexpr BaseType_t pdTRUE = 1;
constexpr BaseType_t pdFALSE = 0;
constexpr BaseType_t pdPASS = pdTRUE;
constexpr TickType_t pdMS_TO_TICKS(uint32_t ms) { return ms; }

struct portMUX_TYPE { unsigned depth; };
#define portMUX_INITIALIZER_UNLOCKED {0}
inline void portENTER_CRITICAL(portMUX_TYPE* mux) { ++mux->depth; }
inline void portEXIT_CRITICAL(portMUX_TYPE* mux) { --mux->depth; }
inline void portENTER_CRITICAL_ISR(portMUX_TYPE* mux) { portENTER_CRITICAL(mux); }
inline void portEXIT_CRITICAL_ISR(portMUX_TYPE* mux) { portEXIT_CRITICAL(mux); }
inline void portYIELD_FROM_ISR() {}
inline void portYIELD_FROM_ISR(BaseType_t) {}
