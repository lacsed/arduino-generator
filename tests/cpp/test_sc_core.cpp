#include "EdgeDetector.h"
#include "ScCore.h"
#include <cassert>
#include <type_traits>
#include <utility>
#include <vector>

static_assert(SC_SIZE_VECTOR(0) == 1 && SC_SIZE_VECTOR(1) == 1, "minimum mask size");
static_assert(SC_SIZE_VECTOR(7) == 1 && SC_SIZE_VECTOR(8) == 1, "single byte");
static_assert(SC_SIZE_VECTOR(9) == 2 && SC_SIZE_VECTOR(16) == 2, "two bytes");
static_assert(SC_SIZE_VECTOR(17) == 3 && SC_SIZE_VECTOR(32) == 4, "multi-byte masks");
static_assert(SC_EVENT_BYTES == (SC_NUM_EVENTS + 7U) / 8U, "packed mask size");
#if SC_ARCH_32BIT
static_assert(sizeof(ScEventMask) == SC_EVENT_WORDS * sizeof(uint32_t), "word layout");
#else
static_assert(sizeof(ScEventMask) == SC_EVENT_BYTES, "byte layout");
#endif
using ExpectedEventId = std::conditional<(SC_NUM_EVENTS <= 255), uint8_t, uint16_t>::type;
using ExpectedStateId = std::conditional<(SC_MAX_STATES <= 255), uint8_t, uint16_t>::type;
static_assert(std::is_same<Event, ScEventMask>::value, "legacy alias");
static_assert(std::is_same<ScEventId, ExpectedEventId>::value, "event ID width");
static_assert(std::is_same<ScStateId, ExpectedStateId>::value, "state ID width");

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

void testBootPolicies() {
    ScInputChannel ch{};
    for (auto mode : {ScTriggerMode::Rising, ScTriggerMode::Falling,
                      ScTriggerMode::LevelHigh, ScTriggerMode::LevelLow}) {
        const bool active = mode == ScTriggerMode::Rising || mode == ScTriggerMode::LevelHigh;
        scInputInit(ch, mode, 2, active, 10);
        assert(ch.bootPolicy == SC_BOOT_IGNORE_UNTIL_RELEASED);
        assert(!ch.pending && !scInputHasBootFault(ch));
        assert(!scInputPollEdge(ch, active, 11));
        assert(!scInputPollEdge(ch, !active, 12));
        assert(!scInputPollEdge(ch, active, 13));  // Bounce is not a release.
        assert(!scInputPollEdge(ch, !active, 14));
        assert(!scInputPollEdge(ch, !active, 16));
        assert(!scInputPollEdge(ch, active, 17));
        assert(scInputPollEdge(ch, active, 19));

        scInputInit(ch, mode, 0, active, 20, SC_BOOT_EMIT_IF_ACTIVE);
        assert(ch.pending && !scInputHasBootFault(ch));
        assert(scInputPollEdge(ch, active, 21));
        scInputAckEdge(ch);
        assert(!scInputPollEdge(ch, !active, 22));

        scInputInit(ch, mode, 0, active, 30, SC_BOOT_FAULT_IF_ACTIVE);
        assert(!ch.pending && scInputHasBootFault(ch));
        assert(!scInputPollEdge(ch, active, 31));
        assert(!scInputPollEdge(ch, !active, 32));
        assert(scInputHasBootFault(ch));

        for (auto policy : {SC_BOOT_IGNORE_UNTIL_RELEASED, SC_BOOT_EMIT_IF_ACTIVE,
                            SC_BOOT_FAULT_IF_ACTIVE}) {
            scInputInit(ch, mode, 0, !active, 40, policy);
            assert(!ch.pending && !scInputHasBootFault(ch));
            assert(scInputPollEdge(ch, active, 41));
        }
    }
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

void checkCompressedMasks(const ScAutomatonDesc& dense, const ScAutomatonDesc& compressed) {
    ScAutomaton reference(&dense), plant(&compressed);
    ScEventMask inputs{};
    scMaskFillAll(inputs);
    ScEngine baseline(&reference, 1, nullptr, 0, {}, inputs, onePerStep);
    ScEngine engine(&plant, 1, nullptr, 0, {}, inputs, onePerStep);

    for (ScStateId state = 0; state < dense.numStates; ++state) {
        reference.commitState(state);
        plant.commitState(state);
        ScEventMask expected{}, actual = inputs;  // A sparse or empty row must clear stale bits.
        reference.getEnabledEvents(expected);
        plant.getEnabledEvents(actual);
        assert(scMaskEqual(actual, expected));

        // Try every event independently, including disabled events and terminal states.
        for (size_t i = 0; i < SC_NUM_EVENTS; ++i) {
            const ScEventId id = static_cast<ScEventId>(i);
            baseline.reset();
            engine.reset();
            reference.commitState(state);
            plant.commitState(state);
            ScStateId next, target;
            assert(reference.tryResolveEvent(id, next) == plant.tryResolveEvent(id, target));
            assert(next == target);
            assert(baseline.enqueueUncontrollable(id));
            assert(engine.enqueueUncontrollable(id));
            const uint8_t fired = baseline.step(1);
            assert(fired == scMaskGetBit(expected, i));
            assert(engine.step(1) == fired);
            assert(plant.currentState() == reference.currentState());
            assert(engine.impossibleEventCount() == baseline.impossibleEventCount());
        }
    }
}

void testDeduplicatedMasks() {
    static const uint8_t alphabet[SC_EVENT_BYTES] SC_PROGMEM = {0x0f};
    static const ScStateId rowIndex[] SC_PROGMEM = {1, 0, 0, 1};
    uint8_t rows[2 * SC_EVENT_BYTES] = {0x05};
    rows[SC_EVENT_BYTES] = 0x0a;
    uint8_t denseRows[4 * SC_EVENT_BYTES] = {0x0a};
    denseRows[SC_EVENT_BYTES] = denseRows[2 * SC_EVENT_BYTES] = 0x05;
    denseRows[3 * SC_EVENT_BYTES] = 0x0a;
    const auto advance = [](ScStateId state, ScEventId) -> ScStateId { return (state + 1) % 4; };
    const ScAutomatonDesc dense{4, 0, alphabet, denseRows, advance, nullptr, nullptr, nullptr};
    const ScAutomatonDesc compressed{4, 0, alphabet, rows, advance, nullptr, nullptr, nullptr,
                                     nullptr, nullptr, nullptr, rowIndex};
    checkCompressedMasks(dense, compressed);
}

void testCsrDerivedMasks() {
    constexpr ScEventId last = SC_NUM_EVENTS - 1;
    static const ScTransitionOffset offsets[] SC_PROGMEM = {0, 2, 2, 3};
    static const ScEventId events[] SC_PROGMEM = {0, last, 1};
    static const ScStateId targets[] SC_PROGMEM = {1, 2, 0};
    ScEventMask alphabet{};
    scMaskFillAll(alphabet);
    uint8_t denseRows[3 * SC_EVENT_BYTES] = {0x01};
    denseRows[last / 8] |= 1U << (last % 8);
    denseRows[2 * SC_EVENT_BYTES] = 0x02;
    const ScAutomatonDesc dense{3, 0, alphabet.bytes, denseRows, nullptr, nullptr, nullptr, nullptr,
                                offsets, events, targets};
    const ScAutomatonDesc derived{3, 0, alphabet.bytes, nullptr, nullptr, nullptr, nullptr, nullptr,
                                  offsets, events, targets};
    checkCompressedMasks(dense, derived);
}

void testPlantComposition() {
    const ScEventMask a{{0x03}}, b{{0x06}};
    const auto descA = singleState(a, a);
    uint8_t enabledB[2 * SC_EVENT_BYTES]{};
    enabledB[0] = 0x04;
    enabledB[SC_EVENT_BYTES] = 0x02;
    const ScAutomatonDesc descB{2, 0, b.bytes, enabledB,
        [](ScStateId state, ScEventId id) -> ScStateId { return id == 2 ? 1 : state; },
        nullptr, nullptr, nullptr};
    ScAutomaton plants[]{ScAutomaton(&descA), ScAutomaton(&descB)};
    const ScEventMask inputs{{0x07}};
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
    const ScEventMask first{{0x03}}, second{{0x06}}, shared{{0x02}};
    const auto desc1 = singleState(first, shared);
    const auto desc2 = singleState(second, shared);
    ScAutomaton supervisors[]{ScAutomaton(&desc1), ScAutomaton(&desc2)};
    const ScEventMask alphabet{{0x0f}}, plantEnabled{{0x0d}};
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
    const ScEventMask onlyE3{{0x08}};
    assert(scMaskEqual(enabled, onlyE3));  // The plant also forbids e1.
    engine.setControllableRequests(alphabet);
    assert(engine.step(1) == 1);
    assert(engine.step(2) == 0);  // Only disabled requests remain.
}

using Events = std::vector<std::pair<ScEventId, uint32_t>>;
Events executed;

void recordEvent(ScEventId id, uint32_t now) { executed.emplace_back(id, now); }

void testEffectiveEnabledSet() {
    // e0: input vetoed by S; e1: command vetoed by S; e2: command vetoed by P;
    // e3: allowed command. Leave other bits unclassified, even when P and S agree.
    ScEventMask alphabet{};
    scMaskFillAll(alphabet);
    ScEventMask p = alphabet, s = alphabet;
    scMaskSetBit(p, 2, false);
    scMaskSetBit(s, 0, false);
    scMaskSetBit(s, 1, false);
    const auto plantDesc = singleState(alphabet, p);
    const auto supDesc = singleState(alphabet, s);
    ScAutomaton plant(&plantDesc), supervisor(&supDesc);
    const ScEventMask inputs{{0x01}}, outputs{{0x0e}}, expected{{0x09}};
    ScEngine engine(&plant, 1, &supervisor, 1, outputs, inputs, onePerStep);
    engine.reset();
    ScEventMask enabled{};
    engine.computeEnabledEvents(enabled);
    assert(scMaskEqual(enabled, expected));
}

unsigned safeCalls;
ScSafeReason safeReason;

void onSafeOutputs(ScSafeReason reason) {
    ++safeCalls;
    safeReason = reason;
}

void testSupervisorDesync() {
    const ScEventId input = 0, command = 1;
    const ScEventMask alphabet{{3}}, inputs{{1}}, outputs{{2}};
    uint8_t plantRows[2 * SC_EVENT_BYTES] = {3};
    plantRows[SC_EVENT_BYTES] = 2;
    const ScAutomatonDesc plantDesc{2, 0, alphabet.bytes, plantRows,
        [](ScStateId, ScEventId id) -> ScStateId { return id == 0 ? 1 : 0; },
        nullptr, nullptr, nullptr};
    // The supervisor only expects the input after a command.
    uint8_t supRows[2 * SC_EVENT_BYTES] = {2};
    supRows[SC_EVENT_BYTES] = 1;
    const ScTransitionOffset offsets[] = {0, 1, 2};
    const ScEventId events[] = {command, input};
    const ScStateId targets[] = {1, 0};
    const ScAutomatonDesc supDesc{2, 0, alphabet.bytes, supRows, nullptr,
        nullptr, nullptr, nullptr, offsets, events, targets};
    ScAutomaton plant(&plantDesc), supervisor(&supDesc);
    auto config = onePerStep;
    config.onSafeOutputs = onSafeOutputs;
    config.onEventExecuted = recordEvent;
    ScEngine engine(&plant, 1, &supervisor, 1, outputs, inputs, config);
    safeCalls = 0;
    executed.clear();
    engine.reset();
    assert(!engine.isSupervisorFaulted() && safeCalls == 0);
    assert(engine.enqueueUncontrollable(input));
    assert(engine.step(10) == 1);
    assert(plant.currentState() == 1 && supervisor.currentState() == 0);
    assert(engine.isSupervisorFaulted() && engine.supervisorFaultCount() == 1);
    assert(engine.lastSafeReason() == SC_SAFE_SUPERVISOR_DESYNC && safeReason == SC_SAFE_SUPERVISOR_DESYNC);
    assert(plant.stateEnteredAtMs() == 10 && supervisor.stateEnteredAtMs() == 0);
    assert(safeCalls == 1 && engine.impossibleEventCount() == 0);

    assert(engine.requestControllable(command));
    assert(engine.step(11) == 0);
    assert(plant.currentState() == 1 && supervisor.currentState() == 0);
    assert((executed == Events{{input, 10}}));
    assert(safeCalls == 1);
    engine.clearFault();
    assert(engine.lastSafeReason() == SC_SAFE_NONE);
    assert(!engine.isSupervisorFaulted() && engine.supervisorFaultCount() == 1);
    assert(engine.step(12) == 1);  // Pending command is now eligible.
    assert(plant.currentState() == 0 && supervisor.currentState() == 1);
    assert((executed == Events{{input, 10}, {command, 12}}));

    engine.reset();
    assert(engine.enqueueUncontrollable(input));
    assert(engine.step(13) == 1 && engine.isSupervisorFaulted());
    assert(safeCalls == 2);
    engine.reset();
    assert(!engine.isSupervisorFaulted() && engine.supervisorFaultCount() == 0);
    assert(plant.currentState() == 0 && supervisor.currentState() == 0);
    assert(engine.requestControllable(command));
    assert(engine.step(14) == 1 && supervisor.currentState() == 1);
    assert(engine.enqueueUncontrollable(input));
    assert(engine.step(15) == 1 && supervisor.currentState() == 0);
    assert(!engine.isSupervisorFaulted() && safeCalls == 2);
}

void testDynamicPolicy() {
    // e0 is physical, e1 and e3 are eligible, e2 is vetoed by the supervisor.
    const ScEventMask alphabet{{0x0f}}, inputs{{1}}, outputs{{0x0e}}, allowed{{0x0b}};
    const auto plantDesc = singleState(alphabet, alphabet);
    const auto supDesc = singleState(alphabet, allowed);
    ScAutomaton plant(&plantDesc), supervisor(&supDesc);
    static ScEventId pick;
    static unsigned calls;
    static uint32_t timestamp;
    static ScEventMask seen;
    const auto choose = [](const ScEventMask& candidates, const ScEngine& engine, uint32_t nowMs) {
        assert(engine.plantCount() == 1 && engine.plantState(0) == 0);
        assert(engine.supervisorCount() == 1 && engine.supervisorState(0) == 0);
        ++calls;
        timestamp = nowMs;
        seen = candidates;
        return pick;
    };
    const ScEventId order[] = {3, 1};  // Invalid picks must not use this order.
    const ScEngineConfig config{ScPriorityPolicy::DynamicPolicy, 1, order, 2, recordEvent,
                                nullptr, choose};
    ScEngine engine(&plant, 1, &supervisor, 1, outputs, inputs, config);
    engine.reset();
    executed.clear();
    calls = 0;
    assert(engine.requestControllable(2));
    assert(engine.step(9) == 0 && calls == 0);
    engine.setControllableRequests(alphabet);
    pick = SC_INVALID_EVENT;
    assert(engine.step(10) == 0 && calls == 1 && timestamp == 10);
    const ScEventMask expected{{0x0a}};
    assert(scMaskEqual(seen, expected) && engine.invalidPolicyPickCount() == 0);
    pick = 3;
    assert(engine.step(11) == 1 && calls == 2 && timestamp == 11);
    assert(scMaskEqual(seen, expected) && engine.invalidPolicyPickCount() == 0);
    assert(engine.step(12) == 1);  // e3 no longer requested; fall back to e1.
    const ScEventMask onlyOne{{2}};
    assert(scMaskEqual(seen, onlyOne) && engine.invalidPolicyPickCount() == 1);
    engine.setControllableRequests(outputs);
    pick = 2;
    assert(engine.step(13) == 1 && engine.invalidPolicyPickCount() == 2);
    engine.setControllableRequests(outputs);
    assert((executed == Events{{3, 11}, {1, 12}, {1, 13}}));
    // At full ID capacity the sentinel is the only non-event value.
    if (SC_NUM_EVENTS < SC_INVALID_EVENT) {
        pick = static_cast<ScEventId>(SC_NUM_EVENTS);
        assert(engine.step(14) == 1 && engine.invalidPolicyPickCount() == 3);
        assert(executed.back() == Events::value_type(1, 14));
    }
    engine.reset();
    assert(engine.invalidPolicyPickCount() == 0);
}

void testArming() {
    const ScEventMask alphabet{{3}}, inputs{{1}}, outputs{{2}};
    uint8_t rows[2 * SC_EVENT_BYTES] = {3};
    rows[SC_EVENT_BYTES] = 3;
    const ScAutomatonDesc desc{2, 0, alphabet.bytes, rows,
        [](ScStateId state, ScEventId) -> ScStateId { return 1 - state; },
        nullptr, nullptr, nullptr};
    ScAutomaton plant(&desc);
    constexpr ScEngineConfig config{ScPriorityPolicy::RoundRobin, 0, nullptr, 0, nullptr, onSafeOutputs};
    ScEngine engine(&plant, 1, nullptr, 0, outputs, inputs, config);
    safeCalls = 0;
    assert(engine.isArmed() && engine.lastSafeReason() == SC_SAFE_NONE);
    assert(engine.requestControllable(1));
    engine.disarm();
    assert(!engine.isArmed() && engine.lastSafeReason() == SC_SAFE_MANUAL_DISARM);
    assert(safeCalls == 1 && safeReason == SC_SAFE_MANUAL_DISARM);
    engine.arm();
    assert(engine.isArmed() && engine.lastSafeReason() == SC_SAFE_NONE);
    assert(engine.step(1) == 0);

    engine.triggerEmergencyStop();
    assert(!engine.isArmed() && engine.lastSafeReason() == SC_SAFE_EMERGENCY_STOP);
    assert(safeCalls == 2 && safeReason == SC_SAFE_EMERGENCY_STOP);
    engine.clearFault();
    assert(!engine.isArmed() && engine.lastSafeReason() == SC_SAFE_EMERGENCY_STOP);
    engine.setControllableRequests(outputs);
    assert(engine.enqueueUncontrollable(0));
    assert(engine.step(2) == 1 && engine.plantState(0) == 1);
    assert(engine.step(3) == 0);
    engine.arm();
    assert(engine.step(4) == 0);
    assert(engine.requestControllable(1));
    assert(engine.step(5) == 1 && engine.plantState(0) == 0);

    ScInputChannel ch{};
    scInputInit(ch, ScTriggerMode::Falling, 0, false, 6, SC_BOOT_FAULT_IF_ACTIVE);
    if (scInputHasBootFault(ch)) engine.disarm(SC_SAFE_BOOT_UNSAFE);
    engine.reset(false, 6);
    assert(!engine.isArmed() && engine.lastSafeReason() == SC_SAFE_BOOT_UNSAFE);
    assert(safeCalls == 3 && safeReason == SC_SAFE_BOOT_UNSAFE);
}

void testStateTimeouts() {
    const ScEventMask monitored{{7}}, other{{8}}, inputs{{0x0d}}, outputs{{2}};
    uint8_t rows[2 * SC_EVENT_BYTES] = {7};
    rows[SC_EVENT_BYTES] = 7;
    const ScAutomatonDesc desc{2, 0, monitored.bytes, rows,
        [](ScStateId state, ScEventId id) -> ScStateId { return id == 0 ? 1 - state : state; },
        nullptr, nullptr, nullptr};
    const auto otherDesc = singleState(other, other);
    ScAutomaton plants[]{ScAutomaton(&otherDesc), ScAutomaton(&desc)};
    constexpr ScStateId unmatched = SC_MAX_STATES > 255 ? 256 : 2;
    static const ScStateTimeoutRule rules[] SC_PROGMEM = {
        {0, 0, 2},  // Out of bounds.
        {0, unmatched, 1},  // In wide models the low byte alone would match state 0.
        {32, 0, 1}, {70000, 1, 1}
    };
    constexpr ScEngineConfig config{ScPriorityPolicy::RoundRobin, 1, nullptr, 0, nullptr,
                                    onSafeOutputs, nullptr, ScRequestPolicy::Latched, rules, 4};
    ScEngine engine(plants, 2, nullptr, 0, outputs, inputs, config);
    safeCalls = 0;
    engine.reset(false, 0xfffffff0U);
    assert(plants[1].stateEnteredAtMs() == 0xfffffff0U);
    assert(engine.step(0x0f) == 0 && !engine.isSupervisorFaulted());
    assert(engine.requestControllable(1));
    assert(engine.stepWithIngress(0x10, nullptr) == 0 && engine.isSupervisorFaulted());
    assert(engine.lastSafeReason() == SC_SAFE_STATE_TIMEOUT);
    assert(safeCalls == 1 && safeReason == SC_SAFE_STATE_TIMEOUT);
    assert(engine.step(0x11) == 0 && safeCalls == 1);
    assert(engine.enqueueUncontrollable(0));
    assert(engine.step(0x12) == 1 && engine.plantState(1) == 1);
    assert(engine.isSupervisorFaulted());
    engine.clearFault();
    assert(!engine.isSupervisorFaulted() && engine.lastSafeReason() == SC_SAFE_NONE);

    engine.reset(false, 100);
    assert(engine.enqueueUncontrollable(2));  // Participating self-loop.
    assert(engine.step(131) == 1 && plants[1].stateEnteredAtMs() == 131);
    assert(engine.enqueueUncontrollable(3));  // Only the other plant progresses.
    assert(engine.step(162) == 1 && !engine.isSupervisorFaulted());
    assert(plants[0].stateEnteredAtMs() == 162 && plants[1].stateEnteredAtMs() == 131);
    assert(engine.step(163) == 0 && engine.isSupervisorFaulted() && safeCalls == 2);

    engine.reset(false, 200);
    assert(engine.enqueueUncontrollable(0));
    assert(engine.step(231) == 1 && plants[1].stateEnteredAtMs() == 231);
    assert(engine.step(70230) == 0 && !engine.isSupervisorFaulted());
    assert(engine.step(70231) == 0 && engine.isSupervisorFaulted() && safeCalls == 3);
    engine.disarm();
    engine.arm();
    assert(!engine.isArmed());  // A latched fault blocks arming.
    engine.clearFault();
    assert(engine.step(70232) == 0 && !engine.isSupervisorFaulted());
    assert(safeCalls == 4 && safeReason == SC_SAFE_MANUAL_DISARM);
}

void testRequestExpiration() {
    const ScEventMask alphabet{{7}}, inputs{{1}}, outputs{{6}};
    const auto desc = singleState(alphabet, alphabet);
    ScAutomaton plant(&desc);
    for (auto policy : {ScRequestPolicy::Latched, ScRequestPolicy::SingleCycle}) {
        auto config = onePerStep;
        config.requestPolicy = policy;
        ScEngine engine(&plant, 1, nullptr, 0, outputs, inputs, config);
        engine.reset();
        engine.setControllableRequests(outputs);
        assert(engine.enqueueUncontrollable(0));
        assert(engine.stepWithIngress(1, nullptr) == 1);
        assert(engine.step(2) == (policy == ScRequestPolicy::Latched));
        engine.setControllableRequests(outputs);
        assert(engine.step(3) == 1);
        assert(engine.step(4) == (policy == ScRequestPolicy::Latched));
        engine.setControllableRequests(outputs);
        engine.clearAllControllableRequests();
        assert(engine.step(5) == 0);
    }
}

void testFifoAndCap() {
    const ScEventMask alphabet{{0x0f}}, inputs{{0x0e}}, outputs{{1}};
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

void testRetryEdgeOnFullQueue() {
    const ScEventMask inputs{{3}};
    const auto desc = singleState(inputs, inputs);
    ScAutomaton plant(&desc);
    auto config = onePerStep;
    config.onEventExecuted = recordEvent;
    ScEngine engine(&plant, 1, nullptr, 0, {}, inputs, config);
    engine.reset();
    executed.clear();
    for (size_t i = 0; i < SC_EVENT_QUEUE_CAPACITY; ++i)
        assert(engine.enqueueUncontrollable(0));

    ScInputChannel channel{};
    scInputInit(channel, ScTriggerMode::Rising, 0);
    assert(scInputPollEdge(channel, true, 1));
    assert(!engine.enqueueUncontrollable(1));  // No acknowledgement on failure.
    assert(channel.pending && engine.queueOverflowCount() == 1);
    assert(engine.step(2) == 1);
    assert(engine.queueSize() == SC_EVENT_QUEUE_CAPACITY - 1);
    assert(scInputPollEdge(channel, true, 3));  // Same level, no second edge.
    assert(engine.enqueueUncontrollable(1));
    scInputAckEdge(channel);
    assert(!channel.pending && !scInputPollEdge(channel, true, 4));
    for (size_t i = 0; i < SC_EVENT_QUEUE_CAPACITY; ++i)
        assert(engine.step(5) == 1);
    assert(executed.size() == SC_EVENT_QUEUE_CAPACITY + 1);
    assert(executed.back() == Events::value_type(1, 5));
    assert(engine.step(6) == 0);
}

void testScheduling() {
    const ScEventMask outputs{{0x05}};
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

ScEngine* callbackEngine;

void checkReentrancyGuard() {
    // A command is pending and enabled, so an unguarded step would execute it.
    assert(callbackEngine->step(99) == 0);
    callbackEngine->reset();
    ScEventMask enabled{};
    callbackEngine->computeEnabledEvents(enabled);
    const ScEventMask after{{0x06}};
    assert(scMaskEqual(enabled, after));
}

void testPostCommitAndReentrancy() {
    // Initially P blocks e1 and S blocks e2. Both must be enabled by the time
    // the first supervisor hook runs, even with both caches primed.
    const ScEventMask alphabet{{7}}, inputs{{1}}, outputs{{6}};
    uint8_t plantRows[2 * SC_EVENT_BYTES] = {5};
    uint8_t supRows[2 * SC_EVENT_BYTES] = {3};
    plantRows[SC_EVENT_BYTES] = supRows[SC_EVENT_BYTES] = 6;
    const auto advance = [](ScStateId, ScEventId) -> ScStateId { return 1; };
    const ScAutomatonDesc plantDesc{2, 0, alphabet.bytes, plantRows, advance, nullptr, nullptr, nullptr};
    const ScAutomatonDesc supDesc{2, 0, alphabet.bytes, supRows, advance,
        [](ScStateId state) {
            assert(state == 1);
            ScEventMask enabled{};
            callbackEngine->computeEnabledEvents(enabled);
            const ScEventMask after{{6}};
            assert(scMaskEqual(enabled, after));
            hooks.emplace_back(Hook::Enter, state);
            checkReentrancyGuard();
        }, nullptr, nullptr};
    ScAutomaton plant(&plantDesc), supervisor(&supDesc);
    auto config = onePerStep;
    config.onEventExecuted = [](ScEventId id, uint32_t now) {
        recordEvent(id, now);
        if (id == 0) checkReentrancyGuard();
    };
    ScEngine engine(&plant, 1, &supervisor, 1, outputs, inputs, config);
    callbackEngine = &engine;
    engine.reset(false);
    executed.clear();
    hooks.clear();
    ScEventMask enabled{};
    engine.computeEnabledEvents(enabled);
    assert(scMaskEqual(enabled, inputs));
    assert(engine.requestControllable(1));
    assert(engine.enqueueUncontrollable(0));
    assert(engine.step(10) == 1);
    assert((hooks == Hooks{{Hook::Enter, 1}}));
    assert((executed == Events{{0, 10}}));
    assert(plant.currentState() == 1 && supervisor.currentState() == 1);
    assert(engine.step(11) == 1);
    assert((executed == Events{{0, 10}, {1, 11}}));
    callbackEngine = nullptr;
    hooks.clear();
}

void testSelfLoopAction() {
    const ScEventMask outputs{{2}};
    auto desc = singleState(outputs, outputs);
    desc.onEnterState = [](ScStateId state) { hooks.emplace_back(Hook::Enter, state); };
    desc.onExitState = [](ScStateId state) { hooks.emplace_back(Hook::Exit, state); };
    ScAutomaton plant(&desc);
    auto config = onePerStep;
    config.onEventExecuted = recordEvent;
    ScEngine engine(&plant, 1, nullptr, 0, outputs, {}, config);
    engine.reset(false);
    executed.clear();
    hooks.clear();
    assert(engine.requestControllable(1));
    assert(engine.step(1234) == 1);
    assert(plant.currentState() == 0 && hooks.empty());
    assert((executed == Events{{1, 1234}}));
}

void testBoundedImpossibleEvents() {
    const ScEventMask alphabet{{3}}, inputs{{1}}, outputs{{2}};
    auto desc = singleState(alphabet, outputs);
    desc.onStateLoop = [](ScStateId state) { hooks.emplace_back(Hook::Loop, state); };
    ScAutomaton plant(&desc);
    ScEngine engine(&plant, 1, nullptr, 0, outputs, inputs, onePerStep);
    engine.reset();
    hooks.clear();
    assert(engine.requestControllable(1));
    for (size_t i = 0; i < SC_EVENT_QUEUE_CAPACITY; ++i)
        assert(engine.enqueueUncontrollable(0));
    assert(engine.step(1) == 0);
    assert(engine.queueSize() == 0 && engine.impossibleEventCount() == SC_EVENT_QUEUE_CAPACITY);
    assert((hooks == Hooks{{Hook::Loop, 0}}));

    // Simulate continuous ISR ingress. Fail on an extra read instead of hanging.
    static size_t reads;
    reads = 0;
    assert(engine.stepWithIngress(2, [](ScEventId& id) {
        assert(++reads <= SC_EVENT_QUEUE_CAPACITY);
        id = 0;
        return true;
    }) == 0);
    assert(reads == SC_EVENT_QUEUE_CAPACITY);
    assert(engine.impossibleEventCount() == 2 * SC_EVENT_QUEUE_CAPACITY);
    assert((hooks == Hooks{{Hook::Loop, 0}, {Hook::Loop, 0}}));
    assert(engine.step(3) == 1);  // The command survived both bursts.
    assert(!engine.isSupervisorFaulted());
    engine.reset();
    assert(engine.impossibleEventCount() == 0);
    hooks.clear();
}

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
    uint8_t enabled[2 * SC_EVENT_BYTES] = {0xFF, 0x03};
    enabled[SC_EVENT_BYTES] = 0x03;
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
    testBootPolicies();
#if SC_NUM_EVENTS >= 16
    testCsrTransitions();
#endif
#if SC_NUM_EVENTS >= 4
    testQueue();
    testDeduplicatedMasks();
    testCsrDerivedMasks();
    testPlantComposition();
    testSupervisorComposition();
    testEffectiveEnabledSet();
    testSupervisorDesync();
    testDynamicPolicy();
    testArming();
    testStateTimeouts();
    testRequestExpiration();
    testFifoAndCap();
    testRetryEdgeOnFullQueue();
    testScheduling();
    testPostCommitAndReentrancy();
    testSelfLoopAction();
    testBoundedImpossibleEvents();
    testLifecycle();
#endif
}
