#include "ScConfig.h"
#include "ScHal.h"
#include "ScCore.h"
#if SC_PLATFORM_ESP32 && SC_HAS_FREERTOS && defined(SC_ENABLE_ESP32_FREERTOS)
#include "ScEsp32Runner.h"
static bool runnerStarted = false;
#endif
#if defined(SC_ENABLE_TELEMETRY) || defined(SC_ENABLE_TELEMETRY_SERIAL) || \
    defined(SC_ENABLE_TELEMETRY_MQTT) || defined(SC_ENABLE_TELEMETRY_BLE) || \
    defined(SC_ENABLE_TELEMETRY_ESPNOW)
#include "ScTelemetry.h"
#define SC_SKETCH_EVENT_CALLBACK ScTelemetry::onEvent
#else
#define SC_SKETCH_EVENT_CALLBACK nullptr
#endif

// Generated bindings: scCreateEngine(callback) returns a persistent ScEngine&
// with its model-specific masks, priority order and transition budget.
// UserHooks.h supplies scUserSetup(ScEngine&) and scPollInputs(ScEngine&, uint32_t).
#include "ScGeneratedModel.h"
#include "UserHooks.h"

static ScEngine* scEngine = nullptr;

static void pollInputs(uint32_t nowMs) {
    scPollInputs(*scEngine, nowMs);
}

void setup() {
    scHalInit();
#ifdef SC_ENABLE_TELEMETRY_SERIAL
    Serial.begin(115200);
    static ScSerialTransport<decltype(Serial)> serialTransport(Serial);
    ScTelemetry::begin(serialTransport);
#endif
    scEngine = &scCreateEngine(SC_SKETCH_EVENT_CALLBACK);
    scEngine->reset();
#if SC_PLATFORM_ESP32 && SC_HAS_FREERTOS && defined(SC_ENABLE_ESP32_FREERTOS)
    ScEsp32Runner::prepare();
#endif
    // Other transports can call ScTelemetry::begin() from scUserSetup.
    scUserSetup(*scEngine);
#if SC_PLATFORM_ESP32 && SC_HAS_FREERTOS && defined(SC_ENABLE_ESP32_FREERTOS)
    ScEsp32RunnerConfig cfg;
    runnerStarted = ScEsp32Runner::start(scEngine, pollInputs, cfg);
#endif
}

void loop() {
#if SC_PLATFORM_ESP32 && SC_HAS_FREERTOS && defined(SC_ENABLE_ESP32_FREERTOS)
    if (runnerStarted) {
        scHalDelayMs(100);
    } else {
        ScEsp32Runner::pollFallback();
    }
#else
    const uint32_t nowMs = scHalMillis();
    pollInputs(nowMs);
    scEngine->step(nowMs);
#endif
}
