#include "ScHal.h"
#include "ScCore.h"
#include <cassert>

int main() {
    scHalInit();
    const uint8_t saved = SREG;
    scHalCriticalEnter();
    scHalCriticalEnter();
    ScEventQueue queue;
    assert(queue.pushFromIsr(0));
    scHalCriticalExit();
    assert(!bit_is_set(SREG, SREG_I));
    scHalCriticalExit();
    assert(SREG == saved);

    static const uint16_t word SC_PROGMEM = 0xabcd;
    static const uint8_t alphabet[SC_EVENT_BYTES] SC_PROGMEM = {1};
    static const uint8_t enabled[2 * SC_EVENT_BYTES] SC_PROGMEM = {1};
    assert(SC_READ_WORD(&word) == 0xabcd);
    ScEventMask inputs{};
    scMaskFromProgmem(inputs, alphabet);
    assert(scMaskGetBit(inputs, 0));

    const ScAutomatonDesc desc{2, 0, alphabet, enabled,
        [](ScStateId, ScEventId) -> ScStateId { return 1; }, nullptr, nullptr, nullptr};
    ScAutomaton plant(&desc);
    const ScEngineConfig config{ScPriorityPolicy::RoundRobin, 1, nullptr, 0, nullptr};
    ScEngine engine(&plant, 1, nullptr, 0, {}, inputs, config);
    engine.reset();
    ScEventId event{};
    assert(queue.pop(event));
    assert(engine.enqueueUncontrollableFromIsr(event));
    assert(engine.step(scHalMillis()) == 1);
    assert(plant.currentState() == 1);
    assert(SREG == saved);

    scHalWatchdogReset();
    const uint32_t start = scHalMillis();
    scHalLightSleepMs(2);
    assert(scHalMillis() - start == 2);
}
