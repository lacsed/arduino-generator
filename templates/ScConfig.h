#pragma once

#if !defined(SC_NO_GENERATED_CONFIG) && defined(__has_include)
#if __has_include("ScGeneratedConfig.h")
#include "ScGeneratedConfig.h"
#endif
#endif

#include "ScPlatform.h"

#ifndef SC_NUM_EVENTS
#define SC_NUM_EVENTS 8U
#endif
#define SC_SIZE_VECTOR(n) (((n) == 0UL) ? 1UL : (((uint32_t)(n) + 7UL) / 8UL))
#define SC_EVENT_BYTES SC_SIZE_VECTOR(SC_NUM_EVENTS)

#ifndef SC_MAX_STATES
#define SC_MAX_STATES 255U
#endif
#ifndef SC_EVENT_QUEUE_CAPACITY
#define SC_EVENT_QUEUE_CAPACITY 16U
#endif
static_assert(SC_EVENT_QUEUE_CAPACITY > 0 && SC_EVENT_QUEUE_CAPACITY < 65535U,
              "SC_EVENT_QUEUE_CAPACITY must be between 1 and 65534");
#ifndef SC_MAX_TRANSITIONS_PER_CYCLE
#define SC_MAX_TRANSITIONS_PER_CYCLE 1U
#endif
#ifndef SC_DEFAULT_DEBOUNCE_MS
#define SC_DEFAULT_DEBOUNCE_MS 20U
#endif
#ifndef SC_AVOID_SLEEP_WITH_USB_CDC
#define SC_AVOID_SLEEP_WITH_USB_CDC 1
#endif

#if SC_NUM_EVENTS <= 255U
typedef uint8_t ScEventId;
#else
typedef uint16_t ScEventId;
#endif
#define SC_INVALID_EVENT ((ScEventId)~(ScEventId)0)

#if SC_MAX_STATES <= 255U
typedef uint8_t ScStateId;
#else
typedef uint16_t ScStateId;
#endif
