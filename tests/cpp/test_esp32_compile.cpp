#include "ScEsp32Runner.h"
#include "ScHal.h"
#include "ScTelemetry.h"
#include <cassert>

int main() {
    scHalInit();
    scHalCriticalEnter();
    scHalCriticalExit();
    scHalLightSleepMs(7);
    assert(mockSleepCalls == 1 && mockWakeupUs == 7000);

    Serial.begin(115200);
    ScSerialTransport<decltype(Serial)> transport(Serial);
    ScTelemetry::begin(transport, [](ScEventId) { return "input"; });
    const ScEventMask inputs{{1}};
    const ScAutomatonDesc desc{1, 0, inputs.bytes, inputs.bytes,
        [](ScStateId state, ScEventId) { return state; }, nullptr, nullptr, nullptr};
    ScAutomaton plant(&desc);
    const ScEngineConfig config{ScPriorityPolicy::RoundRobin, 1, nullptr, 0, ScTelemetry::onEvent};
    ScEngine engine(&plant, 1, nullptr, 0, {}, inputs, config);
    engine.reset();
    assert(engine.enqueueUncontrollable(0));
    assert(engine.step(123) == 1);
    assert(Serial.output == "123\t0\tinput\n");

    assert(!scPushEventFromIsr(0));
    ScEsp32RunnerConfig runner;
    runner.enableWatchdog = true;
    runner.idleSleepMs = 7;
    assert(ScEsp32Runner::start(&engine, nullptr, runner));
    assert(mockTask != nullptr);
    // No background task drains this queue in the single-threaded mock.
    for (size_t i = 0; i < SC_EVENT_QUEUE_CAPACITY; ++i) {
        assert(scPushEventFromIsr(0));
    }
    assert(!scPushEventFromIsr(0));
}
