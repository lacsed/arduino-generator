#include "ScEsp32Runner.h"

#if SC_PLATFORM_ESP32 && SC_HAS_FREERTOS && defined(SC_ENABLE_ESP32_FREERTOS)
#include "ScHal.h"

namespace {
struct RunnerContext {
    ScEngine* engine;
    void (*pollInputs)(uint32_t);
    ScEsp32RunnerConfig config;
    QueueHandle_t queue;
};

RunnerContext runner{};
QueueHandle_t isrQueue = nullptr;

void runEngine(void*) {
    ScEngine& engine = *runner.engine;
    const ScEsp32RunnerConfig& cfg = runner.config;
    const TickType_t ticks = pdMS_TO_TICKS(cfg.periodMs);
    const bool feedWatchdog = cfg.enableWatchdog && esp_task_wdt_add(nullptr) == ESP_OK;

    for (;;) {
        // Leave excess interrupts queued until the engine has room again.
        ScEventId id;
        while (engine.queueSize() < SC_EVENT_QUEUE_CAPACITY &&
               xQueueReceive(runner.queue, &id, 0) == pdTRUE) {
            engine.enqueueUncontrollable(id);
        }
        const uint32_t now = scHalMillis();
        if (runner.pollInputs) runner.pollInputs(now);
        const uint8_t fired = engine.step(now);
        if (feedWatchdog) scHalWatchdogReset();

        if (cfg.idleSleepMs && !fired && !engine.queueSize() && !uxQueueMessagesWaiting(runner.queue)) {
            scHalLightSleepMs(cfg.idleSleepMs);
        } else {
            vTaskDelay(ticks ? ticks : 1);
        }
    }
}
} // namespace

bool scPushEventFromIsr(ScEventId eventId) {
    QueueHandle_t queue = __atomic_load_n(&isrQueue, __ATOMIC_ACQUIRE);
    if (!queue) return false;
    BaseType_t woken = pdFALSE;
    const bool sent = xQueueSendFromISR(queue, &eventId, &woken) == pdTRUE;
    SC_PORT_YIELD_FROM_ISR(woken);
    return sent;
}

bool ScEsp32Runner::start(ScEngine* engine, void (*pollInputsFn)(uint32_t),
                          const ScEsp32RunnerConfig& cfg) {
    if (!engine || runner.queue || cfg.coreId < 0) return false;
    QueueHandle_t queue = xQueueCreate(SC_EVENT_QUEUE_CAPACITY, sizeof(ScEventId));
    if (!queue) return false;
    runner = {engine, pollInputsFn, cfg, queue};
    const BaseType_t safeCore = (cfg.coreId < SC_CPU_CORES) ? cfg.coreId : (SC_CPU_CORES - 1);
    if (xTaskCreatePinnedToCore(runEngine, "ScEngine", cfg.stackBytes, nullptr,
                                cfg.priority, nullptr, safeCore) != pdPASS) {
        vQueueDelete(queue);
        runner.queue = nullptr;
        return false;
    }
    __atomic_store_n(&isrQueue, queue, __ATOMIC_RELEASE);
    return true;
}
#endif
