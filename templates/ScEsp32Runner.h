#pragma once

#include "ScConfig.h"

#if SC_PLATFORM_ESP32 && SC_HAS_FREERTOS && defined(SC_ENABLE_ESP32_FREERTOS)
#include <esp_attr.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include "ScCore.h"

struct ScEsp32RunnerConfig {
    BaseType_t coreId = 0;
    UBaseType_t priority = 1;
    uint32_t stackBytes = 4096;
    uint32_t periodMs = 1;
    bool enableWatchdog = false;
    uint32_t idleSleepMs = 0;
};

// Returns false before startup or when the interrupt queue is full.
bool SC_IRAM_ATTR scPushEventFromIsr(ScEventId eventId);

class ScEsp32Runner {
public:
    // One long-lived engine owns the ISR queue. Call once from setup().
    static bool start(ScEngine* engine, void (*pollInputsFn)(uint32_t),
                      const ScEsp32RunnerConfig& cfg);
};
#endif
