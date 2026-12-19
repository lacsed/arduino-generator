#include "ScCore.h"

ScEngine::ScEngine(ScAutomaton* plants, size_t numPlants, ScAutomaton* supervisors,
                   size_t numSupervisors, const ScEventMask& controllableMask,
                   const ScEventMask& uncontrollableMask, const ScEngineConfig& config)
    : plants_(plants), numPlants_(plants ? numPlants : 0),
      supervisors_(supervisors), numSupervisors_(supervisors ? numSupervisors : 0),
      controllableMask_(controllableMask), uncontrollableMask_(uncontrollableMask),
      config_(config) {}

void ScEngine::reset(bool invokeEnterHooks) {
    queue_.clear();
    scMaskZero(requests_);
    rrCursor_ = 0;
    for (size_t i = 0; i < numPlants_; ++i) plants_[i].reset(invokeEnterHooks);
    for (size_t i = 0; i < numSupervisors_; ++i) supervisors_[i].reset(invokeEnterHooks);
}

// A component only constrains events in its own alphabet.
static void intersectEnabled(const ScAutomaton* machines, size_t count,
                             ScEventMask& out, ScEventMask* unionAlphabet) {
    scMaskFillAll(out);
    for (size_t i = 0; i < count; ++i) {
        ScEventMask alphabet, enabled;
        machines[i].getAlphabet(alphabet);
        machines[i].getEnabledEvents(enabled);
        if (unionAlphabet) scMaskOr(*unionAlphabet, *unionAlphabet, alphabet);
        scMaskNot(alphabet, alphabet);
        scMaskOr(enabled, enabled, alphabet);
        scMaskAnd(out, out, enabled);
    }
}

void ScEngine::computePlantEnabled(ScEventMask& out) const {
    ScEventMask unionAlphabet{};
    intersectEnabled(plants_, numPlants_, out, &unionAlphabet);
    scMaskAnd(out, out, unionAlphabet);
}

void ScEngine::computeSupervisorEnabled(ScEventMask& out) const {
    intersectEnabled(supervisors_, numSupervisors_, out, nullptr);
}

void ScEngine::computeEnabledEvents(ScEventMask& out) const {
    ScEventMask allowed;
    computePlantEnabled(out);
    computeSupervisorEnabled(allowed);
    scMaskAnd(out, out, allowed);
}

bool ScEngine::enqueueUncontrollable(ScEventId eventId) {
    return scMaskGetBit(uncontrollableMask_, eventId) && queue_.push(eventId);
}

bool ScEngine::enqueueUncontrollableFromIsr(ScEventId eventId) {
    return scMaskGetBit(uncontrollableMask_, eventId) && queue_.pushFromIsr(eventId);
}

bool ScEngine::requestControllable(ScEventId eventId) {
    if (!scMaskGetBit(controllableMask_, eventId)) return false;
    scMaskSetBit(requests_, eventId);
    return true;
}

void ScEngine::clearControllableRequest(ScEventId eventId) {
    scMaskSetBit(requests_, eventId, false);
}

void ScEngine::setControllableRequests(const ScEventMask& requests) {
    scMaskAnd(requests_, requests, controllableMask_);
}

bool ScEngine::selectControllable(ScEventId& eventId) {
    if (scMaskIsZero(requests_)) return false;
    ScEventMask candidates;
    computeEnabledEvents(candidates);
    scMaskAnd(candidates, candidates, requests_);
    if (scMaskIsZero(candidates)) return false;

    const bool roundRobin = config_.controllablePolicy == ScPriorityPolicy::RoundRobin;
    if (!roundRobin && config_.controllablePriorityOrder) {
        for (size_t i = 0; i < config_.controllablePriorityCount; ++i) {
            const ScEventId id = config_.controllablePriorityOrder[i];
            if (scMaskGetBit(candidates, id)) {
                eventId = id;
                return true;
            }
        }
    }

    // Unlisted priorities use ascending event IDs. Wrap without a divide on AVR.
    const size_t count = SC_NUM_EVENTS;
    size_t index = roundRobin ? rrCursor_ : 0;
    for (size_t scanned = 0; scanned < count; ++scanned) {
        const size_t next = index + 1U == count ? 0 : index + 1U;
        if (scMaskGetBit(candidates, index)) {
            eventId = static_cast<ScEventId>(index);
            if (roundRobin) rrCursor_ = static_cast<ScEventId>(next);
            return true;
        }
        index = next;
    }
    return false;
}

void ScEngine::execute(ScEventId eventId, uint32_t nowMs) {
    for (size_t i = 0; i < numSupervisors_; ++i) supervisors_[i].applyEvent(eventId);
    for (size_t i = 0; i < numPlants_; ++i) plants_[i].applyEvent(eventId);
    if (config_.onEventExecuted) config_.onEventExecuted(eventId, nowMs);
}

uint8_t ScEngine::step(uint32_t nowMs) {
    // Zero removes the configured limit, up to the representable return count.
    const uint8_t limit = config_.maxTransitionsPerCycle ? config_.maxTransitionsPerCycle : UINT8_MAX;
    uint8_t fired = 0;
    while (fired < limit) {
        ScEventId eventId;
        if (queue_.pop(eventId)) {
            // Physical occurrences cannot be vetoed by a supervisor. Recheck
            // against the current plant state after every preceding transition.
            ScEventMask possible;
            computePlantEnabled(possible);
            if (!scMaskGetBit(uncontrollableMask_, eventId) || !scMaskGetBit(possible, eventId)) continue;
        } else {
            if (!selectControllable(eventId)) break;
            clearControllableRequest(eventId);
        }
        execute(eventId, nowMs);
        ++fired;
    }
    for (size_t i = 0; i < numPlants_; ++i) plants_[i].runLoop();
    return fired;
}
