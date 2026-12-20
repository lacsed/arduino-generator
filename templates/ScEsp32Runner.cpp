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
uint32_t isrOverflows = 0;
bool taskStarted = false;

bool receiveInterrupt(ScEventId& id) {
    return runner.queue && xQueueReceive(runner.queue, &id, 0) == pdTRUE;
}

uint8_t runCycle() {
    ScEngine& engine = *runner.engine;
    // Bound transfers even if an ISR continuously sends invalid event IDs.
    ScEventId id;
    for (size_t i = 0; i < SC_EVENT_QUEUE_CAPACITY; ++i) {
        if (engine.queueSize() >= SC_EVENT_QUEUE_CAPACITY || !receiveInterrupt(id)) break;
        engine.enqueueUncontrollable(id);
    }
    const uint32_t now = scHalMillis();
    if (runner.pollInputs) runner.pollInputs(now);
    // Include interrupts arriving during polling or while processing a full FIFO.
    return engine.stepWithIngress(now, receiveInterrupt);
}

void runEngine(void*) {
    ScEngine& engine = *runner.engine;
    const ScEsp32RunnerConfig& cfg = runner.config;
    const TickType_t period = pdMS_TO_TICKS(cfg.periodMs);
    const TickType_t ticks = period ? period : 1;
    const TickType_t idle = pdMS_TO_TICKS(cfg.idleSleepMs);
    const bool feedWatchdog = cfg.enableWatchdog && esp_task_wdt_add(nullptr) == ESP_OK;
#if INCLUDE_xTaskDelayUntil || INCLUDE_vTaskDelayUntil
    TickType_t lastWake = xTaskGetTickCount();
#endif

    for (;;) {
        const uint8_t fired = runCycle();
        if (feedWatchdog) scHalWatchdogReset();

        if (cfg.idleSleepMs && !fired && !engine.queueSize()) {
            // Let FreeRTOS manage idle light sleep. The receive atomically waits
            // for work; a separate manual sleep after timeout would race the ISR.
            ScEventId id;
            if (xQueueReceive(runner.queue, &id, idle ? idle : 1) == pdTRUE)
                engine.enqueueUncontrollable(id);
#if INCLUDE_xTaskDelayUntil || INCLUDE_vTaskDelayUntil
            lastWake = xTaskGetTickCount();
#endif
        } else {
#if INCLUDE_xTaskDelayUntil
            xTaskDelayUntil(&lastWake, ticks);
#elif INCLUDE_vTaskDelayUntil
            vTaskDelayUntil(&lastWake, ticks);
#else
            vTaskDelay(ticks);
#endif
        }
    }
}
} // namespace

bool scPushEventFromIsr(ScEventId eventId) {
    QueueHandle_t queue = __atomic_load_n(&isrQueue, __ATOMIC_ACQUIRE);
    if (!queue) return false;
    BaseType_t woken = pdFALSE;
    const bool sent = xQueueSendFromISR(queue, &eventId, &woken) == pdTRUE;
    if (!sent) __atomic_fetch_add(&isrOverflows, 1U, __ATOMIC_RELAXED);
    SC_PORT_YIELD_FROM_ISR(woken);
    return sent;
}

uint32_t scEsp32IsrOverflowCount() {
    return __atomic_load_n(&isrOverflows, __ATOMIC_RELAXED);
}

bool ScEsp32Runner::prepare() {
    if (runner.queue) return true;
    runner.queue = xQueueCreate(SC_EVENT_QUEUE_CAPACITY, sizeof(ScEventId));
    if (!runner.queue) return false;
    __atomic_store_n(&isrQueue, runner.queue, __ATOMIC_RELEASE);
    return true;
}

bool ScEsp32Runner::start(ScEngine* engine, void (*pollInputsFn)(uint32_t),
                          const ScEsp32RunnerConfig& cfg) {
    if (!engine || taskStarted || cfg.coreId < 0) return false;
    runner.engine = engine;
    runner.pollInputs = pollInputsFn;
    runner.config = cfg;
    if (!prepare()) return false;
    const BaseType_t safeCore = (cfg.coreId < SC_CPU_CORES) ? cfg.coreId : (SC_CPU_CORES - 1);
    taskStarted = xTaskCreatePinnedToCore(runEngine, "ScEngine", cfg.stackBytes, nullptr,
                                         cfg.priority, nullptr, safeCore) == pdPASS;
    return taskStarted;
}

void ScEsp32Runner::pollFallback() {
    if (!taskStarted && runner.engine) runCycle();
}
#endif
