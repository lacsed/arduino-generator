// Linked with the generated sketch and the matching Arduino board mocks.
#include "ScGeneratedModel.h"
#include <cassert>
#include <cstring>
#ifdef ESP32
#include <Arduino.h>
#include <freertos/task.h>
static_assert(SC_TARGET_ESP32 && SC_ENABLE_ESP32_FREERTOS && SC_ESP32_LIGHT_SLEEP &&
              SC_ENABLE_TELEMETRY_SERIAL);
#else
static_assert(SC_TARGET_AVR);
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

int main() {
    setup();
    loop();
    static_assert(SC_NUM_EVENTS == 6 && EVENT_01_START != EVENT_01_START_2);
    assert(std::strcmp(scEventName(EVENT_01_START), "01_start") == 0);
    assert(std::strcmp(scEventName(EVENT_01_START_2), "01-start") == 0);
    checkComposition();
#ifdef ESP32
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
