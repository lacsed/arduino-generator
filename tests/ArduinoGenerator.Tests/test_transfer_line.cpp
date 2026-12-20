#include "ScGeneratedModel.h"
#include <cassert>
#include <initializer_list>

static void check(std::initializer_list<ScEventId> trace, std::initializer_list<ScEventId> allowed) {
    scEngine.reset();
    uint32_t now = 0;
    for (auto event : trace) {
        if (event == EVENT_START1 || event == EVENT_START2)
            assert(scEngine.requestControllable(event));
        else
            assert(scEngine.enqueueUncontrollable(event));
        assert(scEngine.step(++now) == 1);
        assert(!scEngine.isSupervisorFaulted());
    }
    ScEventMask actual, expected{};
    scEngine.computeEnabledEvents(actual);
    for (auto event : allowed) scMaskSetBit(expected, event);
    assert(scMaskEqual(actual, expected));
}

int main() {
    scModelInit();
    // Same six reachable configurations and all eight outgoing transitions,
    // independent of the supervisor's internal state numbering.
    check({}, {EVENT_START1});
    check({EVENT_START1}, {EVENT_FINISH1});
    check({EVENT_START1, EVENT_FINISH1}, {EVENT_START2});
    check({EVENT_START1, EVENT_FINISH1, EVENT_START2}, {EVENT_START1, EVENT_FINISH2});
    check({EVENT_START1, EVENT_FINISH1, EVENT_START2, EVENT_FINISH2}, {EVENT_START1});
    check({EVENT_START1, EVENT_FINISH1, EVENT_START2, EVENT_START1}, {EVENT_FINISH1, EVENT_FINISH2});
    // With both machines busy, either finish order must respect the one-slot buffer.
    check({EVENT_START1, EVENT_FINISH1, EVENT_START2, EVENT_START1, EVENT_FINISH2}, {EVENT_FINISH1});
    check({EVENT_START1, EVENT_FINISH1, EVENT_START2, EVENT_START1, EVENT_FINISH1}, {EVENT_FINISH2});
    check({EVENT_START1, EVENT_FINISH1, EVENT_START2, EVENT_START1, EVENT_FINISH1, EVENT_FINISH2}, {EVENT_START2});
}
