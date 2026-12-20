#include "EdgeDetector.h"
#include "ScCore.h"
#include <cassert>
#include <type_traits>
#include <utility>
#include <vector>

static_assert(SC_SIZE_VECTOR(0) == 1 && SC_SIZE_VECTOR(1) == 1);
static_assert(SC_SIZE_VECTOR(7) == 1 && SC_SIZE_VECTOR(8) == 1);
static_assert(SC_SIZE_VECTOR(9) == 2 && SC_SIZE_VECTOR(16) == 2);
static_assert(SC_SIZE_VECTOR(17) == 3 && SC_SIZE_VECTOR(32) == 4);
static_assert(SC_EVENT_BYTES == (SC_NUM_EVENTS + 7U) / 8U);
#if SC_ARCH_32BIT
static_assert(sizeof(ScEventMask) == SC_EVENT_WORDS * sizeof(uint32_t));
#else
static_assert(sizeof(ScEventMask) == SC_EVENT_BYTES);
#endif
static_assert(std::is_same_v<Event, ScEventMask>);
static_assert(std::is_same_v<ScEventId, std::conditional_t<(SC_NUM_EVENTS <= 255), uint8_t, uint16_t>>);
static_assert(std::is_same_v<ScStateId, std::conditional_t<(SC_MAX_STATES <= 255), uint8_t, uint16_t>>);

namespace {

void testBitset() {
    ScEventMask all{}, empty{};
    scMaskFillAll(all);
    assert(!scMaskIsZero(all));
    assert(!scMaskEqual(all, empty));

    // Inspect the storage independently of scMaskGetBit, which hides padding.
    for (size_t n = 0; n <= SC_NUM_EVENTS; ++n) {
        ScEventMask prefix = all, inverse = all;
        scMaskFillAll(prefix, n);
        scMaskNot(inverse, empty, n);
        if (n == SC_NUM_EVENTS) assert(scMaskEqual(prefix, all));
#if SC_ARCH_32BIT
        for (size_t i = 0; i < SC_EVENT_WORDS * 32; ++i) {
            const uint32_t bit = 1UL << (i & 31U);
            assert(bool(prefix.words[i >> 5] & bit) == (i < n));
            assert(bool(inverse.words[i >> 5] & bit) == (i < n));
        }
#else
        for (size_t i = 0; i < SC_EVENT_BYTES * 8; ++i) {
            const uint8_t bit = 1U << (i % 8);
            assert(bool(prefix.bytes[i / 8] & bit) == (i < n));
            assert(bool(inverse.bytes[i / 8] & bit) == (i < n));
        }
#endif
    }

    for (size_t i = 0; i < SC_NUM_EVENTS; ++i) {
        ScEventMask single{}, inverse{}, result{};
        scMaskSetBit(single, i);
        scMaskNot(inverse, single);
        for (size_t j = 0; j < SC_EVENT_BYTES; ++j) {
            const uint8_t expected = j == i / 8 ? (1U << (i % 8)) : 0;
            assert(single.bytes[j] == expected);
            assert(inverse.bytes[j] == (all.bytes[j] ^ expected));
        }
        for (size_t j = 0; j < SC_NUM_EVENTS; ++j) {
            assert(scMaskGetBit(single, j) == (i == j));
            assert(scMaskGetBit(inverse, j) == (i != j));
        }

        scMaskAnd(result, all, single);
        assert(scMaskEqual(result, single));
        scMaskAnd(result, single, inverse);
        assert(scMaskIsZero(result));
        scMaskOr(result, single, inverse);
        assert(scMaskEqual(result, all));
        scMaskOr(result, single, single);
        assert(scMaskEqual(result, single));
        scMaskCopy(result, inverse);
        scMaskNot(result, result);
        assert(scMaskEqual(result, single));
        scMaskSetBit(single, i, false);
        assert(scMaskIsZero(single));
        scMaskZero(result);
        assert(scMaskIsZero(result));
    }

    struct GuardedMask { uint8_t before; ScEventMask mask; uint8_t after; };
    GuardedMask guarded{0xaa, {}, 0xaa};
    scMaskSetBit(guarded.mask, SC_NUM_EVENTS);
    scMaskSetBit(guarded.mask, SC_EVENT_BYTES * 8);
    assert(!scMaskGetBit(guarded.mask, SC_NUM_EVENTS));
    assert(scMaskIsZero(guarded.mask));
    assert(guarded.before == 0xaa && guarded.after == 0xaa);
}

void testEdges() {
    ScInputChannel ch{};
    scInputInit(ch, ScTriggerMode::Rising, 20);
    assert(!scInputUpdate(ch, true, 1));
    assert(!scInputUpdate(ch, false, 8));
    assert(!scInputUpdate(ch, true, 12));
    assert(!scInputUpdate(ch, true, 31));
    assert(!ch.stableState);
    assert(scInputUpdate(ch, true, 32));
    assert(ch.stableState);
    assert(!scInputUpdate(ch, true, 33));
    assert(!scInputUpdate(ch, false, 34));
    assert(!scInputUpdate(ch, false, 54));
    assert(!ch.stableState);

    scInputInit(ch, ScTriggerMode::Falling, 27, true, 0xfffffff0U);
    assert(!scInputUpdate(ch, false, 0xfffffff5U));
    assert(!scInputUpdate(ch, false, 0x0000000fU));  // 26 ms elapsed
    assert(scInputUpdate(ch, false, 0x00000010U));
    assert(!scInputUpdate(ch, false, 0x00000011U));
    assert(!scInputUpdate(ch, true, 20));
    assert(!scInputUpdate(ch, true, 47));

    for (bool active : {false, true}) {
        const auto mode = active ? ScTriggerMode::LevelHigh : ScTriggerMode::LevelLow;
        scInputInit(ch, mode, 2, !active);
        assert(!scInputUpdate(ch, active, 1));
        assert(scInputUpdate(ch, active, 3));
        assert(scInputUpdate(ch, active, 4));
        assert(scInputUpdate(ch, !active, 5));
        assert(!scInputUpdate(ch, !active, 7));
    }

    scInputInit(ch, ScTriggerMode::Rising, 0);
    assert(scInputUpdate(ch, true, 0));
    assert(!scInputUpdate(ch, true, 0));
}

#if SC_NUM_EVENTS >= 4

void testQueue() {
    ScEventQueueT<3> queue;
    ScEventId id{};
    assert(queue.capacity() == 3 && queue.isEmpty());
    assert(!queue.pop(id));
    assert(queue.push(3));
    assert(queue.pushFromIsr(1));
    assert(queue.push(2));
    assert(queue.isFull() && queue.size() == 3);
    assert(queue.overflowCount() == 0);
    assert(!queue.push(0));
    assert(queue.overflowCount() == 1);
    assert(!queue.pushFromIsr(0));
    assert(queue.overflowCount() == 2 && queue.size() == 3);
    assert(queue.pop(id) && id == 3);
    assert(!queue.isFull());
    assert(queue.pushFromIsr(0));  // Wrap the producer while two items remain.
    assert(queue.pop(id) && id == 1);
    assert(queue.pop(id) && id == 2);
    assert(queue.pop(id) && id == 0);
    assert(queue.isEmpty() && !queue.pop(id));
    assert(queue.push(0));
    queue.clear();
    assert(queue.isEmpty() && queue.overflowCount() == 0);
}

ScStateId stay(ScStateId state, ScEventId) { return state; }

ScAutomatonDesc singleState(const ScEventMask& alphabet, const ScEventMask& enabled) {
    return {1, 0, alphabet.bytes, enabled.bytes, stay, nullptr, nullptr, nullptr};
}

constexpr ScEngineConfig onePerStep{ScPriorityPolicy::RoundRobin, 1, nullptr, 0, nullptr};

void testPlantComposition() {
    const ScEventMask a{{0b0011}}, b{{0b0110}};
    const auto descA = singleState(a, a);
    uint8_t enabledB[2 * SC_EVENT_BYTES]{};
    enabledB[0] = 0b0100;
    enabledB[SC_EVENT_BYTES] = 0b0010;
    const ScAutomatonDesc descB{2, 0, b.bytes, enabledB,
        [](ScStateId state, ScEventId id) -> ScStateId { return id == 2 ? 1 : state; },
        nullptr, nullptr, nullptr};
    ScAutomaton plants[]{ScAutomaton(&descA), ScAutomaton(&descB)};
    const ScEventMask inputs{{0b0111}};
    ScEngine engine(plants, 2, nullptr, 0, {}, inputs, onePerStep);
    engine.reset();

    ScEventMask enabled{};
    engine.computePlantEnabled(enabled);
    assert(scMaskGetBit(enabled, 0));
    assert(!scMaskGetBit(enabled, 1));  // A permits e1, but B vetoes it. OR would fail here.
    assert(scMaskGetBit(enabled, 2));
    for (size_t i = 3; i < SC_NUM_EVENTS; ++i) {
        assert(!scMaskGetBit(enabled, i));  // Outside the union of plant alphabets.
    }
    assert(engine.enqueueUncontrollable(2));
    assert(engine.step(10) == 1);
    assert(plants[0].currentState() == 0 && plants[1].currentState() == 1);
    engine.computePlantEnabled(enabled);
    assert(scMaskGetBit(enabled, 1));
    assert(scMaskEqual(enabled, a));
}

void testSupervisorComposition() {
    const ScEventMask first{{0b0011}}, second{{0b0110}}, shared{{0b0010}};
    const auto desc1 = singleState(first, shared);
    const auto desc2 = singleState(second, shared);
    ScAutomaton supervisors[]{ScAutomaton(&desc1), ScAutomaton(&desc2)};
    const ScEventMask alphabet{{0b1111}}, plantEnabled{{0b1101}};
    const auto desc = singleState(alphabet, plantEnabled);
    ScAutomaton plant(&desc);
    ScEngine engine(&plant, 1, supervisors, 2, alphabet, {}, onePerStep);
    engine.reset();

    ScEventMask enabled{};
    engine.computeSupervisorEnabled(enabled);
    assert(!scMaskGetBit(enabled, 0));
    assert(scMaskGetBit(enabled, 1));
    assert(!scMaskGetBit(enabled, 2));
    assert(scMaskGetBit(enabled, 3));  // Neither supervisor observes e3.
    engine.computeEnabledEvents(enabled);
    const ScEventMask onlyE3{{0b1000}};
    assert(scMaskEqual(enabled, onlyE3));  // The plant also forbids e1.
    engine.setControllableRequests(alphabet);
    assert(engine.step(1) == 1);
    assert(engine.step(2) == 0);  // Only disabled requests remain.
}

using Events = std::vector<std::pair<ScEventId, uint32_t>>;
Events executed;

void recordEvent(ScEventId id, uint32_t now) { executed.emplace_back(id, now); }

void testFifoAndCap() {
    const ScEventMask alphabet{{0b1111}}, inputs{{0b1110}}, outputs{{1}};
    const auto desc = singleState(alphabet, alphabet);
    ScAutomaton plant(&desc);
    auto config = onePerStep;
    config.onEventExecuted = recordEvent;
    ScEngine engine(&plant, 1, nullptr, 0, outputs, inputs, config);
    engine.reset();
    executed.clear();
    assert(!engine.enqueueUncontrollable(0));
    assert(!engine.requestControllable(1));
    assert(engine.requestControllable(0));
    assert(engine.enqueueUncontrollable(3));
    assert(engine.enqueueUncontrollableFromIsr(1));
    assert(engine.enqueueUncontrollable(2));
    assert(engine.queueSize() == 3);
    for (uint32_t cycle = 1; cycle <= 3; ++cycle) {
        assert(engine.step(cycle * 10) == 1);
        assert(engine.queueSize() == 3 - cycle);
        assert(executed.size() == cycle);
    }
    assert((executed == Events{{3, 10}, {1, 20}, {2, 30}}));
    assert(engine.step(40) == 1);  // The pending controllable had to wait.
    assert(executed.back() == Events::value_type(0, 40));
    assert(engine.step(50) == 0);

    for (size_t i = 0; i < SC_EVENT_QUEUE_CAPACITY; ++i) {
        assert(engine.enqueueUncontrollable(1));
    }
    assert(!engine.enqueueUncontrollableFromIsr(2));
    assert(engine.queueOverflowCount() == 1);
    assert(engine.requestControllable(0));
    engine.reset();
    assert(engine.queueSize() == 0 && engine.queueOverflowCount() == 0);
    assert(engine.step(60) == 0);
}

void testScheduling() {
    const ScEventMask outputs{{0b0101}};
    const auto desc = singleState(outputs, outputs);
    ScAutomaton plant(&desc);
    const ScEventId order[]{2, 0};
    for (auto policy : {ScPriorityPolicy::RoundRobin, ScPriorityPolicy::DeterministicPriority}) {
        const ScEngineConfig config{policy, 1, order, 2, recordEvent};
        ScEngine engine(&plant, 1, nullptr, 0, outputs, {}, config);
        engine.reset();
        executed.clear();
        for (uint32_t now = 1; now <= 3; ++now) {
            engine.setControllableRequests(outputs);
            assert(engine.step(now) == 1);
        }
        if (policy == ScPriorityPolicy::RoundRobin) {
            // After skipping e1 and firing e2, the next search must start at e3.
            assert((executed == Events{{0, 1}, {2, 2}, {0, 3}}));
        } else {
            assert((executed == Events{{2, 1}, {2, 2}, {2, 3}}));
        }
        engine.setControllableRequests(outputs);
        engine.clearControllableRequest(2);
        assert(engine.step(4) == 1);
        assert(executed.back() == Events::value_type(0, 4));
    }
}

enum class Hook { Enter, Exit, Loop };
using Hooks = std::vector<std::pair<Hook, ScStateId>>;
Hooks hooks;

void testLifecycle() {
    // Exercise the last byte of the state table even for multi-byte masks.
    constexpr ScEventId last = SC_NUM_EVENTS - 1;
    ScEventMask inputs{};
    scMaskSetBit(inputs, last);
    uint8_t enabled[2 * SC_EVENT_BYTES]{};
    enabled[SC_EVENT_BYTES - 1] = inputs.bytes[SC_EVENT_BYTES - 1];
    enabled[2 * SC_EVENT_BYTES - 1] = inputs.bytes[SC_EVENT_BYTES - 1];
    const ScAutomatonDesc desc{2, 0, inputs.bytes, enabled,
        [](ScStateId state, ScEventId) -> ScStateId { return 1 - state; },
        [](ScStateId state) { hooks.emplace_back(Hook::Enter, state); },
        [](ScStateId state) { hooks.emplace_back(Hook::Exit, state); },
        [](ScStateId state) { hooks.emplace_back(Hook::Loop, state); }};
    ScAutomaton plant;
    plant.attach(&desc);
    auto config = onePerStep;
    config.maxTransitionsPerCycle = 2;
    ScEngine engine(&plant, 1, nullptr, 0, {}, inputs, config);
    assert(hooks.empty());
    engine.reset();
    assert((hooks == Hooks{{Hook::Enter, 0}}));

    hooks.clear();
    assert(engine.enqueueUncontrollable(last));
    assert(engine.step(1) == 1);
    assert(plant.currentState() == 1);
    assert((hooks == Hooks{{Hook::Exit, 0}, {Hook::Enter, 1}, {Hook::Loop, 1}}));

    hooks.clear();
    assert(engine.step(2) == 0);
    assert((hooks == Hooks{{Hook::Loop, 1}}));

    hooks.clear();
    assert(engine.enqueueUncontrollable(last));
    assert(engine.enqueueUncontrollable(last));
    assert(engine.step(3) == 2);
    assert((hooks == Hooks{{Hook::Exit, 1}, {Hook::Enter, 0},
                           {Hook::Exit, 0}, {Hook::Enter, 1}, {Hook::Loop, 1}}));

    hooks.clear();
    engine.reset(false);
    assert(plant.currentState() == 0 && hooks.empty());
    engine.reset();
    assert((hooks == Hooks{{Hook::Enter, 0}}));
}

#endif


void testFindNextSetBit() {
    ScEventMask mask{};
    size_t found = 999;
    assert(!scMaskFindNextSetBit(mask, 0, found));
    scMaskSetBit(mask, 0);
    if (SC_NUM_EVENTS > 1) scMaskSetBit(mask, SC_NUM_EVENTS - 1);
    assert(scMaskFindNextSetBit(mask, 0, found) && found == 0);
    if (SC_NUM_EVENTS > 1) {
        assert(scMaskFindNextSetBit(mask, 1, found) && found == SC_NUM_EVENTS - 1);
        assert(scMaskFindNextSetBit(mask, SC_NUM_EVENTS - 1, found) && found == SC_NUM_EVENTS - 1);
    }
    assert(!scMaskFindNextSetBit(mask, SC_NUM_EVENTS, found));
}

#if SC_NUM_EVENTS >= 16
void testCsrTransitions() {
    // State 0 has 10 outgoing transitions (out-degree > 8 -> binary search path).
    // State 1 has 2 outgoing transitions (out-degree <= 8 -> linear scan path).
    static const uint8_t alpha[SC_EVENT_BYTES] SC_PROGMEM = {0xFF, 0x03};
    static const uint8_t enabled[2 * SC_EVENT_BYTES] SC_PROGMEM = {0xFF, 0x03, 0x03, 0x00};
    static const ScTransitionOffset offsets[3] SC_PROGMEM = {0, 10, 12};
    static const ScEventId events[12] SC_PROGMEM = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 1};
    static const ScStateId targets[12] SC_PROGMEM = {1, 0, 1, 0, 1, 0, 1, 0, 1, 1, 0, 0};

    ScAutomatonDesc desc{2, 0, alpha, enabled, nullptr, nullptr, nullptr, nullptr, offsets, events, targets};
    ScAutomaton aut(&desc);
    aut.reset(false);
    assert(aut.currentState() == 0);
    // Undefined event 15 -> self-loop (no change)
    assert(!aut.applyEvent(15));
    assert(aut.currentState() == 0);
    // Binary search hit on event 9 -> state 1
    assert(aut.applyEvent(9));
    assert(aut.currentState() == 1);
    // Linear scan hit on event 0 -> state 0
    assert(aut.applyEvent(0));
    assert(aut.currentState() == 0);
    // Binary search hit on event 0 -> state 1
    assert(aut.applyEvent(0));
    assert(aut.currentState() == 1);
}
#endif

} // namespace

int main() {
    testBitset();
    testFindNextSetBit();
    testEdges();
#if SC_NUM_EVENTS >= 16
    testCsrTransitions();
#endif
#if SC_NUM_EVENTS >= 4
    testQueue();
    testPlantComposition();
    testSupervisorComposition();
    testFifoAndCap();
    testScheduling();
    testLifecycle();
#endif
}
