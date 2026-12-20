// Linked with the generated sketch and the matching Arduino board mocks.
#include "ScGeneratedModel.h"
#include <cassert>
#include <cstring>
#if SC_PLATFORM_ESP32
#include <Arduino.h>
#include <freertos/task.h>
static_assert(SC_HAS_FREERTOS && SC_ENABLE_ESP32_FREERTOS && SC_ESP32_LIGHT_SLEEP && SC_ENABLE_TELEMETRY_SERIAL);
static_assert(SC_IS_RISCV == (SC_PLATFORM_ESP32_C3 || SC_PLATFORM_ESP32_C6 || SC_PLATFORM_ESP32_H2));
#elif SC_PLATFORM_AVR
static_assert(SC_HAS_PROGMEM && !SC_ARCH_32BIT, "AVR flash and byte masks");
#elif SC_PLATFORM_ESP8266
static_assert(SC_HAS_PROGMEM && SC_ARCH_32BIT && !SC_HAS_FREERTOS);
#else
static_assert(SC_PLATFORM_ARDUINO_GENERIC || SC_PLATFORM_HOST);
#endif

void setup();
void loop();

static void checkComposition() {
    ScEventMask enabled;
    scEngine.computeSupervisorEnabled(enabled);
    assert(scMaskGetBit(enabled, EVENT_SHARED_EV));
    scEngine.computePlantEnabled(enabled);
    assert(!scMaskGetBit(enabled, EVENT_SHARED_EV));
    assert(!scMaskGetBit(enabled, EVENT_01_START));
    assert(!scMaskGetBit(enabled, EVENT_01_START_2));

    // PlantB must see its sensor before the pending shared request can fire.
    assert(scEngine.requestControllable(EVENT_SHARED_EV));
    assert(scEngine.step(1) == 0);
    assert(scEngine.enqueueUncontrollable(EVENT_SENSOR_B));
    assert(scEngine.step(2) == 1);
    scEngine.computeEnabledEvents(enabled);
    assert(scMaskGetBit(enabled, EVENT_SHARED_EV));
    assert(scMaskGetBit(enabled, EVENT_INICIO_1));
    assert(!scMaskGetBit(enabled, EVENT_SWITCH));  // Sensor interlock

    assert(scEngine.step(3) == 1);
    scEngine.computeEnabledEvents(enabled);
    assert(!scMaskGetBit(enabled, EVENT_SHARED_EV));
    assert(!scMaskGetBit(enabled, EVENT_INICIO_1));  // Start interlock
    assert(scMaskGetBit(enabled, EVENT_SWITCH));
}

static void checkWideMasksAndCsr() {
    static_assert(SC_NUM_EVENTS == 263 && SC_MAX_TRANSITIONS == 256, "wide model");
    static_assert(sizeof(ScTransitionOffset) == 2 && sizeof(ScEventId) == 2, "wide IDs");
    static_assert(sizeof(ScMaskUnit) == (SC_PLATFORM_AVR ? 1 : 4), "mask layout");
    static_assert(EVENT_CHOICE_255 > 31 && EVENT_WIDE_SENSOR > 255, "high event bits");
    scEngine.reset();
    assert(!scEngine.requestControllable(EVENT_WIDE_SENSOR));
    assert(!scEngine.enqueueUncontrollable(EVENT_CHOICE_255));
    assert(scEngine.requestControllable(EVENT_CHOICE_255));
    assert(scEngine.enqueueUncontrollable(EVENT_WIDE_SENSOR));
    assert(scEngine.step(5) == 1);
    ScEventMask enabled;
    scEngine.computeEnabledEvents(enabled);
    assert(!scMaskGetBit(enabled, EVENT_WIDE_SENSOR));
    assert(scMaskGetBit(enabled, EVENT_CHOICE_255));
    assert(scEngine.step(6) == 1);
    scEngine.computeEnabledEvents(enabled);
    assert(!scMaskGetBit(enabled, EVENT_CHOICE_255));
}

int main() {
    setup();
    loop();
    static_assert(EVENT_01_START != EVENT_01_START_2, "distinct event IDs after sanitization");
    assert(std::strcmp(scEventName(EVENT_01_START), "01_start") == 0);
    assert(std::strcmp(scEventName(EVENT_01_START_2), "01-start") == 0);
    checkComposition();
    checkWideMasksAndCsr();
#if SC_PLATFORM_ESP32
    // The mock registers the runner but leaves engine stepping to the test.
    assert(mockTask != nullptr);
    scEngine.reset();
    Serial.output.clear();
    assert(scEngine.requestControllable(EVENT_SWITCH));
    assert(scEngine.requestControllable(EVENT_INICIO_1));
    assert(scEngine.step(4) == 1);
    assert(Serial.output == "4\t" + std::to_string(EVENT_INICIO_1) + "\tinício-1\n");
#endif
}
